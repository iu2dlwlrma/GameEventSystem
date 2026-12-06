#include "GameEventPropertyHelper.h"
#include "GameEventBlueprintLibrary.h"
#include "GameEventTypes.h"
#include "UObject/GarbageCollection.h"

namespace
{
	void CollectPropertyReferencesRecursive(FReferenceCollector& Collector, const FProperty* Property, void* DataPtr)
	{
		if (!Property || !DataPtr)
		{
			return;
		}

		const int32 ArrayDim = Property->ArrayDim;
		const int32 ElementSize = Property->GetElementSize();

		for (int32 DimIndex = 0; DimIndex < ArrayDim; ++DimIndex)
		{
			void* ElemPtr = static_cast<uint8*>(DataPtr) + static_cast<size_t>(DimIndex) * ElementSize;

			if (const FObjectProperty* ObjProp = CastField<FObjectProperty>(Property))
			{
				TObjectPtr<UObject> ObjectValue = ObjProp->GetObjectPropertyValue(ElemPtr);
				if (ObjectValue)
				{
					Collector.AddReferencedObject(ObjectValue);
					ObjProp->SetObjectPropertyValue(ElemPtr, ObjectValue.Get());
				}
			}
			else if (const FStructProperty* StructProp = CastField<FStructProperty>(Property))
			{
				if (UScriptStruct* ScriptStruct = StructProp->Struct)
				{
					for (TFieldIterator<FProperty> FieldIt(ScriptStruct); FieldIt; ++FieldIt)
					{
						FProperty* FieldProp = *FieldIt;
						CollectPropertyReferencesRecursive(Collector, FieldProp, FieldProp->ContainerPtrToValuePtr<void>(ElemPtr));
					}
				}
			}
			else if (const FArrayProperty* ArrayProp = CastField<FArrayProperty>(Property))
			{
				FScriptArrayHelper ArrayHelper(ArrayProp, ElemPtr);
				for (int32 i = 0; i < ArrayHelper.Num(); ++i)
				{
					CollectPropertyReferencesRecursive(Collector, ArrayProp->Inner, ArrayHelper.GetRawPtr(i));
				}
			}
			else if (const FSetProperty* SetProp = CastField<FSetProperty>(Property))
			{
				FScriptSetHelper SetHelper(SetProp, ElemPtr);
				for (int32 SparseIndex = 0; SparseIndex < SetHelper.GetMaxIndex(); ++SparseIndex)
				{
					if (SetHelper.IsValidIndex(SparseIndex))
					{
						CollectPropertyReferencesRecursive(Collector, SetProp->ElementProp, SetHelper.GetElementPtr(SparseIndex));
					}
				}
			}
			else if (const FMapProperty* MapProp = CastField<FMapProperty>(Property))
			{
				FScriptMapHelper MapHelper(MapProp, ElemPtr);
				for (int32 SparseIndex = 0; SparseIndex < MapHelper.GetMaxIndex(); ++SparseIndex)
				{
					if (MapHelper.IsValidIndex(SparseIndex))
					{
						CollectPropertyReferencesRecursive(Collector, MapProp->KeyProp, MapHelper.GetKeyPtr(SparseIndex));
						CollectPropertyReferencesRecursive(Collector, MapProp->ValueProp, MapHelper.GetValuePtr(SparseIndex));
					}
				}
			}
		}
	}
}

FPinnedPropertyValue::~FPinnedPropertyValue()
{
	Reset();
}

FPinnedPropertyValue::FPinnedPropertyValue(FPinnedPropertyValue&& Other) noexcept
	: Property(MoveTemp(Other.Property))
	, PropertyOwner(Other.PropertyOwner)
	, Data(Other.Data)
{
	Other.Property = nullptr;
	Other.PropertyOwner = nullptr;
	Other.Data = nullptr;
}

FPinnedPropertyValue& FPinnedPropertyValue::operator=(FPinnedPropertyValue&& Other) noexcept
{
	if (this != &Other)
	{
		Reset();
		Property = MoveTemp(Other.Property);
		PropertyOwner = Other.PropertyOwner;
		Data = Other.Data;
		Other.Property = nullptr;
		Other.PropertyOwner = nullptr;
		Other.Data = nullptr;
	}
	return *this;
}

bool FPinnedPropertyValue::InitializeFrom(const FPropertyContext& Source)
{
	Reset();

	FProperty* Prop = Source.Property.Get();
	if (!Prop || !Source.PropertyPtr)
	{
		return false;
	}

	const int32 Size = Prop->GetSize();
	if (Size <= 0)
	{
		return false;
	}

	const int32 Alignment = FMath::Max(Prop->GetMinAlignment(), 1);
	Data = FMemory::Malloc(Size, Alignment);
	if (!Data)
	{
		return false;
	}

	Prop->InitializeValue(Data);
	Prop->CopyCompleteValue(Data, Source.PropertyPtr);
	Property = Prop;
	PropertyOwner = Prop->GetOwnerUObject();
	return true;
}

void FPinnedPropertyValue::Reset()
{
	if (Data != nullptr)
	{
		if (FProperty* Prop = Property.Get())
		{
			Prop->DestroyValue(Data);
		}
		FMemory::Free(Data);
		Data = nullptr;
	}
	Property = nullptr;
	PropertyOwner = nullptr;
}

void FPinnedPropertyValue::AddReferencedObjects(FReferenceCollector& Collector)
{
	if (PropertyOwner)
	{
		Collector.AddReferencedObject(PropertyOwner);
	}
	if (FProperty* Prop = Property.Get(); Prop && Data)
	{
		CollectPropertyReferencesRecursive(Collector, Prop, Data);
	}
}

TSharedPtr<FPinnedEventPayload> FPinnedEventPayload::Create(const TArray<FPropertyContext>& SourceContexts)
{
	if (SourceContexts.Num() == 0)
	{
		return nullptr;
	}

	TSharedPtr<FPinnedEventPayload> Payload = MakeShared<FPinnedEventPayload>();
	Payload->StoredValues.Reserve(SourceContexts.Num());
	Payload->PropertyContexts.Reserve(SourceContexts.Num());

	for (const FPropertyContext& SourceContext : SourceContexts)
	{
		FPinnedPropertyValue& Stored = Payload->StoredValues.Emplace_GetRef();
		if (Stored.InitializeFrom(SourceContext))
		{
			Payload->PropertyContexts.Add(Stored.ToPropertyContext());
		}
		else
		{
			Payload->PropertyContexts.Add(FPropertyContext());
		}
	}

	return Payload;
}

void FPinnedEventPayload::AddReferencedObjects(FReferenceCollector& Collector)
{
	for (FPinnedPropertyValue& Value : StoredValues)
	{
		Value.AddReferencedObjects(Collector);
	}
}

FGameEventPropertyCache& FGameEventPropertyCache::Get()
{
	static FGameEventPropertyCache Instance;
	return Instance;
}

FFieldVariant FGameEventPropertyCache::GetPropertyOwner()
{
	return FFieldVariant(UGameEventBlueprintLibrary::StaticClass());
}

FGameEventPropertyCache::~FGameEventPropertyCache()
{
	Clear();
}

FProperty* FGameEventPropertyCache::GetOrCreateProperty(std::atomic<FProperty*>& CacheSlot, TFunctionRef<FProperty*()> Creator)
{
	FScopeLock Lock(&CacheCriticalSection);

	if (FProperty* Existing = CacheSlot.load(std::memory_order_acquire))
	{
		return Existing;
	}

	FProperty* Created = Creator();
	if (Created != nullptr)
	{
		OwnedProperties.Add(Created);
		RegisteredSlots.Add(&CacheSlot);
		CacheSlot.store(Created, std::memory_order_release);
	}

	return Created;
}

void FGameEventPropertyCache::Clear()
{
	FScopeLock Lock(&CacheCriticalSection);

	for (std::atomic<FProperty*>* Slot : RegisteredSlots)
	{
		if (Slot)
		{
			Slot->store(nullptr, std::memory_order_release);
		}
	}
	RegisteredSlots.Empty();

	for (FProperty* Prop : OwnedProperties)
	{
		delete Prop;
	}
	OwnedProperties.Empty();
}
