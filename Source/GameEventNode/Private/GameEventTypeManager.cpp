#include "GameEventTypeManager.h"
#include "GameEventNodeTypes.h"
#include "GameEventNodeLog.h"
#include "K2Node/K2Node_AddListener.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "Modules/ModuleManager.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/UnrealType.h"

const FName FGameEventTypeManager::EventSignaturesAssetTagName(TEXT("GameEventSystem_EventSignatures"));
TSharedPtr<FGameEventTypeManager> FGameEventTypeManager::TypeManagerPtr = nullptr;

FGameEventTypeManager::FGameEventTypeManager() = default;

FGameEventTypeManager::~FGameEventTypeManager()
{
	Shutdown();
	TypeRegistry.ClearAll();
}

FGameEventTypeManager* FGameEventTypeManager::Get()
{
	if (!TypeManagerPtr.IsValid())
	{
		TypeManagerPtr = MakeShared<FGameEventTypeManager>();
		UE_LOG_GAS_INFO(TEXT("GameEventTypeManager instance created successfully, hash: 0x%08X"), GetTypeHash(TypeManagerPtr));
	}
	return TypeManagerPtr.Get();
}

FGameEventTypeManager* FGameEventTypeManager::TryGet()
{
	return TypeManagerPtr.Get();
}

void FGameEventTypeManager::Destroy()
{
	if (TypeManagerPtr.IsValid())
	{
		TypeManagerPtr->Shutdown();
		TypeManagerPtr.Reset();
	}
}

void FGameEventTypeManager::Initialize()
{
	if (bInitialized)
	{
		return;
	}
	bInitialized = true;

#if WITH_EDITOR
	ExtraTagsDelegateHandle = UObject::FAssetRegistryTag::OnGetExtraObjectTagsWithContext.AddRaw(
		this, &FGameEventTypeManager::HandleGetExtraObjectTags);

	if (FAssetRegistryModule* AssetRegistryModule = FModuleManager::LoadModulePtr<FAssetRegistryModule>(TEXT("AssetRegistry")))
	{
		IAssetRegistry& AssetRegistry = AssetRegistryModule->Get();

		FilesLoadedDelegateHandle = AssetRegistry.OnFilesLoaded().AddRaw(this, &FGameEventTypeManager::HandleFilesLoaded);
		AssetAddedDelegateHandle = AssetRegistry.OnAssetAdded().AddRaw(this, &FGameEventTypeManager::HandleAssetAddedOrUpdated);
		AssetUpdatedDelegateHandle = AssetRegistry.OnAssetUpdated().AddRaw(this, &FGameEventTypeManager::HandleAssetAddedOrUpdated);
		AssetUpdatedOnDiskDelegateHandle = AssetRegistry.OnAssetUpdatedOnDisk().AddRaw(this, &FGameEventTypeManager::HandleAssetAddedOrUpdated);
		AssetRemovedDelegateHandle = AssetRegistry.OnAssetRemoved().AddRaw(this, &FGameEventTypeManager::HandleAssetRemoved);
		AssetRenamedDelegateHandle = AssetRegistry.OnAssetRenamed().AddRaw(this, &FGameEventTypeManager::HandleAssetRenamed);

		if (!AssetRegistry.IsLoadingAssets())
		{
			ScanAllBlueprintEventSignatures();
		}
	}
#endif
}

void FGameEventTypeManager::Shutdown()
{
	if (!bInitialized)
	{
		return;
	}
	bInitialized = false;

#if WITH_EDITOR
	if (ExtraTagsDelegateHandle.IsValid())
	{
		UObject::FAssetRegistryTag::OnGetExtraObjectTagsWithContext.Remove(ExtraTagsDelegateHandle);
		ExtraTagsDelegateHandle.Reset();
	}

	if (FAssetRegistryModule* AssetRegistryModule = FModuleManager::GetModulePtr<FAssetRegistryModule>(TEXT("AssetRegistry")))
	{
		if (IAssetRegistry* AssetRegistry = AssetRegistryModule->TryGet())
		{
			AssetRegistry->OnFilesLoaded().Remove(FilesLoadedDelegateHandle);
			AssetRegistry->OnAssetAdded().Remove(AssetAddedDelegateHandle);
			AssetRegistry->OnAssetUpdated().Remove(AssetUpdatedDelegateHandle);
			AssetRegistry->OnAssetUpdatedOnDisk().Remove(AssetUpdatedOnDiskDelegateHandle);
			AssetRegistry->OnAssetRemoved().Remove(AssetRemovedDelegateHandle);
			AssetRegistry->OnAssetRenamed().Remove(AssetRenamedDelegateHandle);
		}
	}

	FilesLoadedDelegateHandle.Reset();
	AssetAddedDelegateHandle.Reset();
	AssetUpdatedDelegateHandle.Reset();
	AssetUpdatedOnDiskDelegateHandle.Reset();
	AssetRemovedDelegateHandle.Reset();
	AssetRenamedDelegateHandle.Reset();
#endif

	FScopeLock Lock(&RegistryCriticalSection);
	EventTypeNotifyGroup.Empty();
	AssetEventSignatures.Empty();
	PersistedEventMap.Empty();
	TypeRegistry.ClearAll();
}

#pragma region "Static"

void FGameEventTypeManager::GetPinTypeFromProperty(FProperty* Property, FName& OutPinCategory, FName& OutPinSubCategory, UObject*& OutSubCategoryObject, FEdGraphTerminalType& OutPinValueType, EPinContainerType& OutContainerType)
{
	OutPinCategory = UEdGraphSchema_K2::PC_Wildcard;
	OutPinSubCategory = NAME_None;
	OutSubCategoryObject = nullptr;
	OutContainerType = EPinContainerType::None;
	OutPinValueType = FEdGraphTerminalType();

	if (!Property)
	{
		return;
	}

	if (const FArrayProperty* ArrayProperty = CastField<FArrayProperty>(Property))
	{
		OutContainerType = EPinContainerType::Array;
		EPinContainerType TempContainer = EPinContainerType::None;
		GetPinTypeFromProperty(ArrayProperty->Inner, OutPinCategory, OutPinSubCategory, OutSubCategoryObject, OutPinValueType, TempContainer);
		return;
	}
	if (const FSetProperty* SetProperty = CastField<FSetProperty>(Property))
	{
		OutContainerType = EPinContainerType::Set;
		EPinContainerType TempContainer = EPinContainerType::None;
		GetPinTypeFromProperty(SetProperty->ElementProp, OutPinCategory, OutPinSubCategory, OutSubCategoryObject, OutPinValueType, TempContainer);
		return;
	}
	if (const FMapProperty* MapProperty = CastField<FMapProperty>(Property))
	{
		OutContainerType = EPinContainerType::Map;

		EPinContainerType TempContainer = EPinContainerType::None;
		FEdGraphTerminalType TempKeyPinValueType;
		GetPinTypeFromProperty(MapProperty->KeyProp, OutPinCategory, OutPinSubCategory, OutSubCategoryObject, TempKeyPinValueType, TempContainer);

		FName ValueCategory, ValueSubCategory;
		UObject* ValueSubCategoryObject = nullptr;
		FEdGraphTerminalType TempValuePinValueType;
		GetPinTypeFromProperty(MapProperty->ValueProp, ValueCategory, ValueSubCategory, ValueSubCategoryObject, TempValuePinValueType, TempContainer);

		OutPinValueType.TerminalCategory = ValueCategory;
		OutPinValueType.TerminalSubCategory = ValueSubCategory;
		OutPinValueType.TerminalSubCategoryObject = MakeWeakObjectPtr(ValueSubCategoryObject);
		return;
	}

	if (const FEnumProperty* EnumProperty = CastField<FEnumProperty>(Property))
	{
		OutPinCategory = UEdGraphSchema_K2::PC_Byte;
		OutSubCategoryObject = EnumProperty->GetEnum();
	}
	else if (const FByteProperty* ByteProperty = CastField<FByteProperty>(Property))
	{
		OutPinCategory = UEdGraphSchema_K2::PC_Byte;
		OutSubCategoryObject = ByteProperty->Enum;
	}
	else if (Property->IsA<FBoolProperty>())
	{
		OutPinCategory = UEdGraphSchema_K2::PC_Boolean;
	}
	else if (Property->IsA<FIntProperty>())
	{
		OutPinCategory = UEdGraphSchema_K2::PC_Int;
	}
	else if (Property->IsA<FInt64Property>())
	{
		OutPinCategory = UEdGraphSchema_K2::PC_Int64;
	}
	else if (Property->IsA<FFloatProperty>())
	{
		OutPinCategory = UEdGraphSchema_K2::PC_Real;
		OutPinSubCategory = UEdGraphSchema_K2::PC_Float;
	}
	else if (Property->IsA<FDoubleProperty>())
	{
		OutPinCategory = UEdGraphSchema_K2::PC_Real;
		OutPinSubCategory = UEdGraphSchema_K2::PC_Double;
	}
	else if (Property->IsA<FStrProperty>())
	{
		OutPinCategory = UEdGraphSchema_K2::PC_String;
	}
	else if (Property->IsA<FTextProperty>())
	{
		OutPinCategory = UEdGraphSchema_K2::PC_Text;
	}
	else if (Property->IsA<FNameProperty>())
	{
		OutPinCategory = UEdGraphSchema_K2::PC_Name;
	}
	else if (const FClassProperty* ClassProperty = CastField<FClassProperty>(Property))
	{
		OutPinCategory = UEdGraphSchema_K2::PC_Class;
		OutSubCategoryObject = ClassProperty->MetaClass;
	}
	else if (const FSoftClassProperty* SoftClassProperty = CastField<FSoftClassProperty>(Property))
	{
		OutPinCategory = UEdGraphSchema_K2::PC_SoftClass;
		OutSubCategoryObject = SoftClassProperty->MetaClass;
	}
	else if (const FObjectProperty* ObjectProperty = CastField<FObjectProperty>(Property))
	{
		OutPinCategory = UEdGraphSchema_K2::PC_Object;
		OutSubCategoryObject = ObjectProperty->PropertyClass;
	}
	else if (const FSoftObjectProperty* SoftObjectProperty = CastField<FSoftObjectProperty>(Property))
	{
		OutPinCategory = UEdGraphSchema_K2::PC_SoftObject;
		OutSubCategoryObject = SoftObjectProperty->PropertyClass;
	}
	else if (const FStructProperty* StructProperty = CastField<FStructProperty>(Property))
	{
		OutPinCategory = UEdGraphSchema_K2::PC_Struct;
		OutSubCategoryObject = StructProperty->Struct;
	}
	else if (const FDelegateProperty* DelegateProperty = CastField<FDelegateProperty>(Property))
	{
		OutPinCategory = UEdGraphSchema_K2::PC_Delegate;
		OutSubCategoryObject = DelegateProperty->SignatureFunction;
	}
	else if (const FMulticastDelegateProperty* MulticastDelegateProperty = CastField<FMulticastDelegateProperty>(Property))
	{
		OutPinCategory = UEdGraphSchema_K2::PC_MCDelegate;
		OutSubCategoryObject = MulticastDelegateProperty->SignatureFunction;
	}
	else
	{
		OutPinCategory = UEdGraphSchema_K2::PC_Wildcard;
	}
}

void FGameEventTypeManager::AddTypeInfoFromProperty(FProperty* Property, FEventTypeInfo& OutTypeInfo)
{
	if (!Property)
	{
		return;
	}

	FName PinCategory;
	FName PinSubCategory;
	UObject* SubCategoryObject = nullptr;
	FEdGraphTerminalType PinValueType;
	EPinContainerType PinContainerType = EPinContainerType::None;

	GetPinTypeFromProperty(Property, PinCategory, PinSubCategory, SubCategoryObject, PinValueType, PinContainerType);

	OutTypeInfo.Add(PinCategory, PinSubCategory, SubCategoryObject, PinValueType, PinContainerType);
}

bool FGameEventTypeManager::AnalyzeUFunctionParameters(const UFunction* Function, FEventTypeInfo& OutTypeInfo)
{
	if (!Function)
	{
		return false;
	}
	OutTypeInfo = FEventTypeInfo();

	// Only inspect CPF_Parm input parameters (exclude local variables, return value, and non-ref out params).
	for (TFieldIterator<FProperty> PropIt(Function); PropIt && (PropIt->PropertyFlags & CPF_Parm); ++PropIt)
	{
		FProperty* Property = *PropIt;
		if (!Property->HasAnyPropertyFlags(CPF_ReturnParm) &&
		    (!Property->HasAnyPropertyFlags(CPF_OutParm) || Property->HasAnyPropertyFlags(CPF_ReferenceParm)))
		{
			AddTypeInfoFromProperty(Property, OutTypeInfo);
		}
	}

	return true;
}

bool FGameEventTypeManager::AnalyzeFunctionSignature(const UClass* ObjectClass, const FString& FunctionName, FEventTypeInfo& OutTypeInfo)
{
	if (!ObjectClass || FunctionName.IsEmpty())
	{
		return false;
	}

	const UFunction* Function = ObjectClass->FindFunctionByName(*FunctionName);
	if (!Function)
	{
		return false;
	}

	return AnalyzeUFunctionParameters(Function, OutTypeInfo);
}

FString FGameEventTypeManager::SerializeEventSignaturesToJson(const TMap<FString, FEventTypeInfo>& Signatures)
{
	TArray<TSharedPtr<FJsonValue>> EventArray;
	EventArray.Reserve(Signatures.Num());

	for (const TPair<FString, FEventTypeInfo>& Pair : Signatures)
	{
		if (Pair.Key.IsEmpty())
		{
			continue;
		}

		TSharedRef<FJsonObject> EventObj = MakeShared<FJsonObject>();
		EventObj->SetStringField(TEXT("event"), Pair.Key);

		TArray<TSharedPtr<FJsonValue>> ParamsArray;
		ParamsArray.Reserve(Pair.Value.Parameters.Num());

		for (const FEventParameterInfo& Param : Pair.Value.Parameters)
		{
			TSharedRef<FJsonObject> ParamObj = MakeShared<FJsonObject>();
			ParamObj->SetStringField(TEXT("cat"), Param.PinCategory.ToString());

			if (!Param.PinSubCategory.IsNone())
			{
				ParamObj->SetStringField(TEXT("sub"), Param.PinSubCategory.ToString());
			}

			const FSoftObjectPath ObjPath = Param.GetEffectiveSubCategoryObjectPath();
			if (ObjPath.IsValid())
			{
				ParamObj->SetStringField(TEXT("obj"), ObjPath.ToString());
			}

			if (Param.ContainerType != EPinContainerType::None)
			{
				ParamObj->SetNumberField(TEXT("ct"), static_cast<int32>(Param.ContainerType));
			}

			if (Param.IsMap())
			{
				ParamObj->SetStringField(TEXT("vcat"), Param.PinValueType.TerminalCategory.ToString());
				if (!Param.PinValueType.TerminalSubCategory.IsNone())
				{
					ParamObj->SetStringField(TEXT("vsub"), Param.PinValueType.TerminalSubCategory.ToString());
				}
				const FSoftObjectPath ValObjPath = Param.GetEffectiveValueSubCategoryObjectPath();
				if (ValObjPath.IsValid())
				{
					ParamObj->SetStringField(TEXT("vobj"), ValObjPath.ToString());
				}
			}

			ParamsArray.Add(MakeShared<FJsonValueObject>(ParamObj));
		}

		EventObj->SetArrayField(TEXT("params"), ParamsArray);
		EventArray.Add(MakeShared<FJsonValueObject>(EventObj));
	}

	FString OutputString;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&OutputString);
	FJsonSerializer::Serialize(EventArray, Writer);
	return OutputString;
}

bool FGameEventTypeManager::DeserializeEventSignaturesFromJson(const FString& JsonString, TMap<FString, FEventTypeInfo>& OutSignatures)
{
	OutSignatures.Empty();
	if (JsonString.IsEmpty())
	{
		return false;
	}

	TArray<TSharedPtr<FJsonValue>> EventArray;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);
	if (!FJsonSerializer::Deserialize(Reader, EventArray))
	{
		return false;
	}

	for (const TSharedPtr<FJsonValue>& EventVal : EventArray)
	{
		const TSharedPtr<FJsonObject>* EventObjPtr = nullptr;
		if (!EventVal.IsValid() || !EventVal->TryGetObject(EventObjPtr) || !EventObjPtr || !(*EventObjPtr).IsValid())
		{
			continue;
		}

		const TSharedPtr<FJsonObject>& EventObj = *EventObjPtr;
		FString EventName;
		if (!EventObj->TryGetStringField(TEXT("event"), EventName) || EventName.IsEmpty())
		{
			continue;
		}

		FEventTypeInfo TypeInfo;
		const TArray<TSharedPtr<FJsonValue>>* ParamsArray = nullptr;
		if (EventObj->TryGetArrayField(TEXT("params"), ParamsArray) && ParamsArray)
		{
			for (const TSharedPtr<FJsonValue>& ParamVal : *ParamsArray)
			{
				const TSharedPtr<FJsonObject>* ParamObjPtr = nullptr;
				if (!ParamVal.IsValid() || !ParamVal->TryGetObject(ParamObjPtr) || !ParamObjPtr || !(*ParamObjPtr).IsValid())
				{
					continue;
				}

				const TSharedPtr<FJsonObject>& ParamObj = *ParamObjPtr;
				FEventParameterInfo ParamInfo;

				FString CategoryStr;
				if (!ParamObj->TryGetStringField(TEXT("cat"), CategoryStr) || CategoryStr.IsEmpty())
				{
					continue;
				}
				ParamInfo.PinCategory = FName(*CategoryStr);

				FString SubCategoryStr;
				if (ParamObj->TryGetStringField(TEXT("sub"), SubCategoryStr) && !SubCategoryStr.IsEmpty())
				{
					ParamInfo.PinSubCategory = FName(*SubCategoryStr);
				}

				FString ObjPathStr;
				if (ParamObj->TryGetStringField(TEXT("obj"), ObjPathStr) && !ObjPathStr.IsEmpty())
				{
					ParamInfo.PinSubCategoryObjectPath = FSoftObjectPath(ObjPathStr);
					ParamInfo.PinSubCategoryObject = ParamInfo.PinSubCategoryObjectPath.ResolveObject();
				}

				int32 ContainerTypeInt = 0;
				if (ParamObj->TryGetNumberField(TEXT("ct"), ContainerTypeInt))
				{
					ParamInfo.ContainerType = static_cast<EPinContainerType>(ContainerTypeInt);
				}

				if (ParamInfo.IsMap())
				{
					FString VCatStr;
					if (ParamObj->TryGetStringField(TEXT("vcat"), VCatStr) && !VCatStr.IsEmpty())
					{
						ParamInfo.PinValueType.TerminalCategory = FName(*VCatStr);
					}

					FString VSubStr;
					if (ParamObj->TryGetStringField(TEXT("vsub"), VSubStr) && !VSubStr.IsEmpty())
					{
						ParamInfo.PinValueType.TerminalSubCategory = FName(*VSubStr);
					}

					FString VObjPathStr;
					if (ParamObj->TryGetStringField(TEXT("vobj"), VObjPathStr) && !VObjPathStr.IsEmpty())
					{
						ParamInfo.ValueSubCategoryObjectPath = FSoftObjectPath(VObjPathStr);
						ParamInfo.PinValueType.TerminalSubCategoryObject = ParamInfo.ValueSubCategoryObjectPath.ResolveObject();
					}
				}

				TypeInfo.Parameters.Add(MoveTemp(ParamInfo));
			}
		}

		OutSignatures.Add(EventName, MoveTemp(TypeInfo));
	}

	return true;
}

#pragma endregion

void FGameEventTypeManager::RegisterEventType(const FString& EventName, const FEventTypeInfo& TypeInfo)
{
	if (EventName.IsEmpty())
	{
		return;
	}

	bool bChanged = true;
	{
		FScopeLock Lock(&RegistryCriticalSection);
		if (const FEventTypeInfo* Existing = TypeRegistry.GetEventTypeInfo(EventName))
		{
			bChanged = (*Existing != TypeInfo);
		}
		TypeRegistry.RegisterEventType(EventName, TypeInfo);
	}

	if (bChanged)
	{
		StartEventTypeNotify(EventName);
	}
}

bool FGameEventTypeManager::GetEventTypeInfo(const FString& EventName, FEventTypeInfo& OutTypeInfo) const
{
	if (EventName.IsEmpty())
	{
		return false;
	}

	bool bFound = false;
	{
		FScopeLock Lock(&RegistryCriticalSection);

		if (const FEventTypeInfo* LiveTypeInfo = TypeRegistry.GetEventTypeInfo(EventName))
		{
			OutTypeInfo = *LiveTypeInfo;
			bFound = true;
		}
		else if (const FEventTypeInfo* PersistedTypeInfo = PersistedEventMap.Find(EventName))
		{
			OutTypeInfo = *PersistedTypeInfo;
			bFound = true;
		}
	}

	if (bFound)
	{
		OutTypeInfo.ResolveObjects();
	}

	return bFound;
}

bool FGameEventTypeManager::IsEventRegistered(const FString& EventName) const
{
	if (EventName.IsEmpty())
	{
		return false;
	}

	FScopeLock Lock(&RegistryCriticalSection);
	return TypeRegistry.IsEventRegistered(EventName) || PersistedEventMap.Contains(EventName);
}

void FGameEventTypeManager::UnregisterEventType(const FString& EventName)
{
	FScopeLock Lock(&RegistryCriticalSection);
	TypeRegistry.UnregisterEventType(EventName);
}

void FGameEventTypeManager::ClearAllEventTypes()
{
	FScopeLock Lock(&RegistryCriticalSection);
	TypeRegistry.ClearAll();
}

TArray<FString> FGameEventTypeManager::GetAllRegisteredEventNames() const
{
	FScopeLock Lock(&RegistryCriticalSection);

	TSet<FString> UniqueNames;
	for (const TPair<FString, FEventTypeInfo>& Pair : PersistedEventMap)
	{
		UniqueNames.Add(Pair.Key);
	}
	for (const TPair<FString, FEventTypeInfo>& Pair : TypeRegistry.EventTypes)
	{
		UniqueNames.Add(Pair.Key);
	}

	return UniqueNames.Array();
}

bool FGameEventTypeManager::AnalyzeAndRegisterFunctionType(const FString& EventName, const UClass* Receiver, const FString& FunctionName)
{
	if (EventName.IsEmpty() || !Receiver || FunctionName.IsEmpty())
	{
		return false;
	}

	FEventTypeInfo TypeInfo;
	if (AnalyzeFunctionSignature(Receiver, FunctionName, TypeInfo))
	{
		RegisterEventType(EventName, TypeInfo);
		UE_LOG_GAS_INFO(TEXT("Event[%s] - Auto-registered function type [%s::%s] -> [%s]"),
		                *EventName,
		                *Receiver->GetName(),
		                *FunctionName,
		                *TypeInfo.ToString());
		return true;
	}

	UE_LOG_GAS_WARNING(TEXT("Event[%s] - Cannot analyze function signature [%s::%s]"),
	                   *EventName,
	                   *Receiver->GetName(),
	                   *FunctionName);
	return false;
}

bool FGameEventTypeManager::BindEventTypeNotify(const FString& EventName, const int32 UniqueID, const TFunction<void()>& Function)
{
	if (EventName.IsEmpty() || !Function)
	{
		return false;
	}

	FScopeLock Lock(&RegistryCriticalSection);
	TMap<int32, TFunction<void()>>& NotifyGroup = EventTypeNotifyGroup.FindOrAdd(EventName);
	NotifyGroup.Add(UniqueID, Function);
	return true;
}

bool FGameEventTypeManager::UnBindEventTypeNotify(const FString& EventName, const int32 UniqueID)
{
	if (EventName.IsEmpty())
	{
		return false;
	}

	FScopeLock Lock(&RegistryCriticalSection);
	if (TMap<int32, TFunction<void()>>* NotifyGroup = EventTypeNotifyGroup.Find(EventName))
	{
		const bool bRemoved = NotifyGroup->Remove(UniqueID) > 0;
		if (NotifyGroup->Num() == 0)
		{
			EventTypeNotifyGroup.Remove(EventName);
		}
		return bRemoved;
	}
	return false;
}

void FGameEventTypeManager::StartEventTypeNotify(const FString& EventName)
{
	if (EventName.IsEmpty())
	{
		return;
	}

	TArray<TFunction<void()>> CallbacksSnapshot;
	{
		FScopeLock Lock(&RegistryCriticalSection);
		if (const TMap<int32, TFunction<void()>>* NotifyGroup = EventTypeNotifyGroup.Find(EventName))
		{
			CallbacksSnapshot.Reserve(NotifyGroup->Num());
			for (const TPair<int32, TFunction<void()>>& Pair : *NotifyGroup)
			{
				if (Pair.Value)
				{
					CallbacksSnapshot.Add(Pair.Value);
				}
			}
		}
	}

	for (const TFunction<void()>& Callback : CallbacksSnapshot)
	{
		Callback();
	}
}

void FGameEventTypeManager::ScanAllBlueprintEventSignatures()
{
#if WITH_EDITOR
	FAssetRegistryModule* AssetRegistryModule = FModuleManager::GetModulePtr<FAssetRegistryModule>(TEXT("AssetRegistry"));
	if (!AssetRegistryModule)
	{
		return;
	}

	IAssetRegistry& AssetRegistry = AssetRegistryModule->Get();
	TArray<FAssetData> TaggedAssets;
	AssetRegistry.GetAssetsByTags({ EventSignaturesAssetTagName }, TaggedAssets);

	TSet<FString> ChangedEvents;
	{
		FScopeLock Lock(&RegistryCriticalSection);
		AssetEventSignatures.Empty();

		for (const FAssetData& AssetData : TaggedAssets)
		{
			FString JsonTagValue;
			if (AssetData.GetTagValue<FString>(EventSignaturesAssetTagName, JsonTagValue) && !JsonTagValue.IsEmpty())
			{
				TMap<FString, FEventTypeInfo> ParsedSignatures;
				if (DeserializeEventSignaturesFromJson(JsonTagValue, ParsedSignatures) && ParsedSignatures.Num() > 0)
				{
					const FName AssetKey(*AssetData.GetSoftObjectPath().ToString());
					AssetEventSignatures.Add(AssetKey, MoveTemp(ParsedSignatures));
				}
			}
		}

		RebuildPersistedEventIndexLocked(&ChangedEvents);
	}

	for (const FString& EventName : ChangedEvents)
	{
		StartEventTypeNotify(EventName);
	}

	UE_LOG_GAS_INFO(TEXT("Scanned AssetRegistry: indexed %d Blueprint assets with GameEvent signatures."), TaggedAssets.Num());
#endif
}

void FGameEventTypeManager::HandleGetExtraObjectTags(FAssetRegistryTagsContext Context) const
{
	if (Context.IsCooking() || Context.GetCaller() == EAssetRegistryTagsCaller::Fast)
	{
		return;
	}

	const UBlueprint* Blueprint = Cast<UBlueprint>(Context.GetObject());
	if (!Blueprint)
	{
		return;
	}

	TMap<FString, FEventTypeInfo> BlueprintEventSignatures;

	auto ScanGraphs = [&BlueprintEventSignatures](const TArray<TObjectPtr<UEdGraph>>& Graphs)
	{
		for (const UEdGraph* Graph : Graphs)
		{
			if (!Graph)
			{
				continue;
			}
			for (const UEdGraphNode* Node : Graph->Nodes)
			{
				if (const UK2Node_AddListener* AddListenerNode = Cast<UK2Node_AddListener>(Node))
				{
					FString EventName;
					FEventTypeInfo TypeInfo;
					if (AddListenerNode->ExtractEventSignature(EventName, TypeInfo) && !EventName.IsEmpty())
					{
						BlueprintEventSignatures.Add(EventName, MoveTemp(TypeInfo));
					}
				}
			}
		}
	};

	ScanGraphs(Blueprint->UbergraphPages);
	ScanGraphs(Blueprint->FunctionGraphs);

	if (BlueprintEventSignatures.Num() > 0)
	{
		const FString SerializedJson = SerializeEventSignaturesToJson(BlueprintEventSignatures);
		if (!SerializedJson.IsEmpty())
		{
			Context.AddTag(UObject::FAssetRegistryTag(
				EventSignaturesAssetTagName,
				SerializedJson,
				UObject::FAssetRegistryTag::TT_Hidden));
		}
	}
}

void FGameEventTypeManager::HandleFilesLoaded()
{
	ScanAllBlueprintEventSignatures();
}

void FGameEventTypeManager::HandleAssetAddedOrUpdated(const FAssetData& AssetData)
{
	ProcessAssetData(AssetData, true);
}

void FGameEventTypeManager::HandleAssetRemoved(const FAssetData& AssetData)
{
	const FName AssetKey(*AssetData.GetSoftObjectPath().ToString());
	RemoveAssetSignaturesByKey(AssetKey, true);
}

void FGameEventTypeManager::HandleAssetRenamed(const FAssetData& AssetData, const FString& OldObjectPath)
{
	const FName OldKey(*OldObjectPath);
	RemoveAssetSignaturesByKey(OldKey, false);
	ProcessAssetData(AssetData, true);
}

void FGameEventTypeManager::ProcessAssetData(const FAssetData& AssetData, bool bNotifyListeners)
{
	const FName AssetKey(*AssetData.GetSoftObjectPath().ToString());
	FString JsonTagValue;
	const bool bHasTag = AssetData.GetTagValue<FString>(EventSignaturesAssetTagName, JsonTagValue) && !JsonTagValue.IsEmpty();

	TSet<FString> ChangedEvents;
	bool bModified = false;

	{
		FScopeLock Lock(&RegistryCriticalSection);

		if (bHasTag)
		{
			TMap<FString, FEventTypeInfo> ParsedSignatures;
			if (DeserializeEventSignaturesFromJson(JsonTagValue, ParsedSignatures) && ParsedSignatures.Num() > 0)
			{
				AssetEventSignatures.Add(AssetKey, MoveTemp(ParsedSignatures));
				bModified = true;
			}
			else if (AssetEventSignatures.Remove(AssetKey) > 0)
			{
				bModified = true;
			}
		}
		else if (AssetEventSignatures.Remove(AssetKey) > 0)
		{
			bModified = true;
		}

		if (bModified)
		{
			RebuildPersistedEventIndexLocked(&ChangedEvents);
		}
	}

	if (bNotifyListeners)
	{
		for (const FString& EventName : ChangedEvents)
		{
			StartEventTypeNotify(EventName);
		}
	}
}

void FGameEventTypeManager::RemoveAssetSignaturesByKey(const FName AssetKey, bool bNotifyListeners)
{
	TSet<FString> ChangedEvents;
	bool bModified = false;

	{
		FScopeLock Lock(&RegistryCriticalSection);
		if (AssetEventSignatures.Remove(AssetKey) > 0)
		{
			bModified = true;
			RebuildPersistedEventIndexLocked(&ChangedEvents);
		}
	}

	if (bModified && bNotifyListeners)
	{
		for (const FString& EventName : ChangedEvents)
		{
			StartEventTypeNotify(EventName);
		}
	}
}

void FGameEventTypeManager::RebuildPersistedEventIndexLocked(TSet<FString>* OutChangedEvents)
{
	TMap<FString, FEventTypeInfo> NewPersistedMap;
	TMap<FString, FName> EventOwnerAssetMap;

	for (const TPair<FName, TMap<FString, FEventTypeInfo>>& AssetPair : AssetEventSignatures)
	{
		for (const TPair<FString, FEventTypeInfo>& EventPair : AssetPair.Value)
		{
			if (const FEventTypeInfo* ExistingInfo = NewPersistedMap.Find(EventPair.Key))
			{
				if (*ExistingInfo != EventPair.Value)
				{
					const FName PreviousAsset = EventOwnerAssetMap.FindRef(EventPair.Key);
					UE_LOG(LogGameEventNode, Warning,
					       TEXT("GameEvent[%s] has conflicting signatures across Blueprint assets: '%s' (%s) vs '%s' (%s)."),
					       *EventPair.Key,
					       *PreviousAsset.ToString(), *ExistingInfo->ToString(),
					       *AssetPair.Key.ToString(), *EventPair.Value.ToString());
				}
			}
			else
			{
				NewPersistedMap.Add(EventPair.Key, EventPair.Value);
				EventOwnerAssetMap.Add(EventPair.Key, AssetPair.Key);
			}
		}
	}

	if (OutChangedEvents)
	{
		for (const TPair<FString, FEventTypeInfo>& Pair : NewPersistedMap)
		{
			const FEventTypeInfo* OldInfo = PersistedEventMap.Find(Pair.Key);
			if (!OldInfo || *OldInfo != Pair.Value)
			{
				OutChangedEvents->Add(Pair.Key);
			}
		}
		for (const TPair<FString, FEventTypeInfo>& OldPair : PersistedEventMap)
		{
			if (!NewPersistedMap.Contains(OldPair.Key))
			{
				OutChangedEvents->Add(OldPair.Key);
			}
		}
	}

	PersistedEventMap = MoveTemp(NewPersistedMap);
}
