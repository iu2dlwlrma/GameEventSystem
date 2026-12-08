#include "GameEventTypeManager.h"
#include "GameEventManager.h"
#include "GameEventNodeTypes.h"
#include "GameEventNodeUtils.h"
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
#include "HAL/IConsoleManager.h"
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

	NativeSignatureObservedHandle = FGameEventManager::OnNativeEventSignatureObserved.AddRaw(
		this, &FGameEventTypeManager::HandleNativeEventSignatureObserved);

	ValidateSignaturesConsoleCmd = IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("GameEvent.ValidateAllSignatures"),
		TEXT("Scan all GameEvent signatures across Blueprints (open + AssetRegistry) and observed C++ events for conflicts."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			if (FGameEventTypeManager* Manager = FGameEventTypeManager::TryGet())
			{
				TArray<FString> Conflicts;
				if (Manager->ValidateAllEventSignatures(Conflicts))
				{
					UE_LOG(LogGameEventNode, Display, TEXT("[GameEvent.ValidateAllSignatures] PASS - 0 conflicts across all registered events."));
				}
				else
				{
					UE_LOG(LogGameEventNode, Error, TEXT("[GameEvent.ValidateAllSignatures] FAIL - found %d conflicting events:"), Conflicts.Num());
					for (const FString& Report : Conflicts)
					{
						UE_LOG(LogGameEventNode, Error, TEXT("  %s"), *Report);
					}
				}
			}
		}),
		ECVF_Default);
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
	if (ValidateSignaturesConsoleCmd)
	{
		IConsoleManager::Get().UnregisterConsoleObject(ValidateSignaturesConsoleCmd);
		ValidateSignaturesConsoleCmd = nullptr;
	}

	if (NativeSignatureObservedHandle.IsValid())
	{
		FGameEventManager::OnNativeEventSignatureObserved.Remove(NativeSignatureObservedHandle);
		NativeSignatureObservedHandle.Reset();
	}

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
	PersistedEventSources.Empty();
	NativeEventSignatures.Empty();
	ObservedNativeRawSignatureCache.Empty();
	LiveNodeSignatures.Empty();
	LiveEventToNodes.Empty();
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

	SubCategoryObject = UGameEventNodeUtils::CanonicalizeSubCategoryObject(SubCategoryObject);
	if (PinValueType.TerminalSubCategoryObject.IsValid())
	{
		PinValueType.TerminalSubCategoryObject = UGameEventNodeUtils::CanonicalizeSubCategoryObject(PinValueType.TerminalSubCategoryObject.Get());
	}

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

void FGameEventTypeManager::NormalizeEventTypeInfo(FEventTypeInfo& TypeInfo)
{
	for (FEventParameterInfo& Param : TypeInfo.Parameters)
	{
		if (Param.PinSubCategoryObject.IsValid())
		{
			UObject* CanonicalObj = UGameEventNodeUtils::CanonicalizeSubCategoryObject(Param.PinSubCategoryObject.Get());
			Param.PinSubCategoryObject = CanonicalObj;
			Param.PinSubCategoryObjectPath = CanonicalObj ? FSoftObjectPath(CanonicalObj) : FSoftObjectPath();
		}

		if (Param.IsMap() && Param.PinValueType.TerminalSubCategoryObject.IsValid())
		{
			UObject* CanonicalValObj = UGameEventNodeUtils::CanonicalizeSubCategoryObject(Param.PinValueType.TerminalSubCategoryObject.Get());
			Param.PinValueType.TerminalSubCategoryObject = CanonicalValObj;
			Param.ValueSubCategoryObjectPath = CanonicalValObj ? FSoftObjectPath(CanonicalValObj) : FSoftObjectPath();
		}
	}
}

void FGameEventTypeManager::RegisterEventType(const FString& EventName, const FEventTypeInfo& TypeInfo)
{
	if (EventName.IsEmpty())
	{
		return;
	}

	FEventTypeInfo NormalizedTypeInfo = TypeInfo;
	NormalizeEventTypeInfo(NormalizedTypeInfo);

	bool bChanged = true;
	{
		FScopeLock Lock(&RegistryCriticalSection);
		if (const FEventTypeInfo* Existing = TypeRegistry.GetEventTypeInfo(EventName))
		{
			bChanged = (*Existing != NormalizedTypeInfo);
		}
		TypeRegistry.RegisterEventType(EventName, NormalizedTypeInfo);
	}

	if (bChanged)
	{
		StartEventTypeNotify(EventName);
	}
}

void FGameEventTypeManager::RegisterNodeEventType(const int32 NodeUniqueID, const FString& EventName, const FEventTypeInfo& TypeInfo, const FName OwnerAssetKey)
{
	if (EventName.IsEmpty())
	{
		UnregisterNodeEventType(NodeUniqueID);
		return;
	}

	FEventTypeInfo NormalizedTypeInfo = TypeInfo;
	NormalizeEventTypeInfo(NormalizedTypeInfo);

	TSet<FString> ChangedEvents;
	{
		FScopeLock Lock(&RegistryCriticalSection);

		FString PreviousEventName;
		if (const FLiveNodeSignature* OldEntry = LiveNodeSignatures.Find(NodeUniqueID))
		{
			PreviousEventName = OldEntry->EventName;
		}

		FLiveNodeSignature& Entry = LiveNodeSignatures.FindOrAdd(NodeUniqueID);
		Entry.EventName = EventName;
		Entry.OwnerAssetKey = OwnerAssetKey;
		Entry.TypeInfo = NormalizedTypeInfo;

		// 同步维护事件名 -> 在线节点倒排索引；改名时先从旧事件名集合移除
		if (!PreviousEventName.IsEmpty() && PreviousEventName != EventName)
		{
			if (TSet<int32>* OldNodeSet = LiveEventToNodes.Find(PreviousEventName))
			{
				OldNodeSet->Remove(NodeUniqueID);
				if (OldNodeSet->Num() == 0)
				{
					LiveEventToNodes.Remove(PreviousEventName);
				}
			}

			if (RefreshLiveEventEntryLocked(PreviousEventName))
			{
				ChangedEvents.Add(PreviousEventName);
			}
		}

		LiveEventToNodes.FindOrAdd(EventName).Add(NodeUniqueID);

		bool bChanged = true;
		if (const FEventTypeInfo* Existing = TypeRegistry.GetEventTypeInfo(EventName))
		{
			bChanged = (*Existing != NormalizedTypeInfo);
		}
		TypeRegistry.RegisterEventType(EventName, NormalizedTypeInfo);
		if (bChanged)
		{
			ChangedEvents.Add(EventName);
		}
	}

	for (const FString& ChangedEvent : ChangedEvents)
	{
		StartEventTypeNotify(ChangedEvent);
	}
}

void FGameEventTypeManager::UnregisterNodeEventType(const int32 NodeUniqueID)
{
	FString ChangedEventName;
	{
		FScopeLock Lock(&RegistryCriticalSection);

		FLiveNodeSignature RemovedEntry;
		if (!LiveNodeSignatures.RemoveAndCopyValue(NodeUniqueID, RemovedEntry))
		{
			return;
		}

		if (!RemovedEntry.EventName.IsEmpty())
		{
			if (TSet<int32>* NodeSet = LiveEventToNodes.Find(RemovedEntry.EventName))
			{
				NodeSet->Remove(NodeUniqueID);
				if (NodeSet->Num() == 0)
				{
					LiveEventToNodes.Remove(RemovedEntry.EventName);
				}
			}

			if (RefreshLiveEventEntryLocked(RemovedEntry.EventName))
			{
				ChangedEventName = RemovedEntry.EventName;
			}
		}
	}

	if (!ChangedEventName.IsEmpty())
	{
		StartEventTypeNotify(ChangedEventName);
	}
}

bool FGameEventTypeManager::FindEventSignatureConflicts(
	const FString& EventName,
	const FEventTypeInfo& ExpectedTypeInfo,
	TArray<FEventSignatureConflict>& OutConflicts,
	const int32 IgnoreNodeUniqueID,
	const FName IgnoreAssetKey) const
{
	OutConflicts.Empty();
	if (EventName.IsEmpty())
	{
		return false;
	}

	FEventTypeInfo NormalizedExpected = ExpectedTypeInfo;
	NormalizeEventTypeInfo(NormalizedExpected);

	FScopeLock Lock(&RegistryCriticalSection);

	// 通过事件名倒排索引 O(1) 定位到监听该事件的在线节点与持久化资产，避免全工程线性遍历
	TSet<FName> LiveAssetKeys;
	if (const TSet<int32>* LiveNodeIDs = LiveEventToNodes.Find(EventName))
	{
		for (const int32 NodeID : *LiveNodeIDs)
		{
			const FLiveNodeSignature* LiveSig = LiveNodeSignatures.Find(NodeID);
			if (!LiveSig)
			{
				continue;
			}
			// 实时内存签名覆盖同资产未保存的磁盘旧标签
			if (!LiveSig->OwnerAssetKey.IsNone())
			{
				LiveAssetKeys.Add(LiveSig->OwnerAssetKey);
			}
			if (NodeID == IgnoreNodeUniqueID)
			{
				continue;
			}
			if (!AreEventSignaturesCompatible(LiveSig->TypeInfo, NormalizedExpected))
			{
				FEventSignatureConflict Conflict;
				Conflict.SourcePath = !LiveSig->OwnerAssetKey.IsNone()
					? LiveSig->OwnerAssetKey.ToString()
					: FString::Printf(TEXT("LiveNode#%d"), NodeID);
				Conflict.TypeInfo = LiveSig->TypeInfo;
				OutConflicts.Add(MoveTemp(Conflict));
			}
		}
	}

	if (const TMap<FName, FEventTypeInfo>* PersistedSources = PersistedEventSources.Find(EventName))
	{
		for (const TPair<FName, FEventTypeInfo>& AssetPair : *PersistedSources)
		{
			if (AssetPair.Key == IgnoreAssetKey || LiveAssetKeys.Contains(AssetPair.Key))
			{
				continue;
			}
			if (!AreEventSignaturesCompatible(AssetPair.Value, NormalizedExpected))
			{
				FEventSignatureConflict Conflict;
				Conflict.SourcePath = AssetPair.Key.ToString();
				Conflict.TypeInfo = AssetPair.Value;
				OutConflicts.Add(MoveTemp(Conflict));
			}
		}
	}

	if (const FEventTypeInfo* NativeInfo = NativeEventSignatures.Find(EventName))
	{
		if (!AreEventSignaturesCompatible(*NativeInfo, NormalizedExpected))
		{
			FEventSignatureConflict Conflict;
			Conflict.SourcePath = TEXT("Native(C++)");
			Conflict.TypeInfo = *NativeInfo;
			OutConflicts.Add(MoveTemp(Conflict));
		}
	}

	return OutConflicts.Num() > 0;
}

bool FGameEventTypeManager::HasAnyEventSignatureConflict(const FString& EventName, TArray<FEventSignatureConflict>& OutSources) const
{
	OutSources.Empty();
	if (EventName.IsEmpty())
	{
		return false;
	}

	FScopeLock Lock(&RegistryCriticalSection);

	// 仅查该事件名在倒排索引中的注册源，复杂度 O(1 + K_listeners)
	TSet<FName> LiveAssetKeys;
	if (const TSet<int32>* LiveNodeIDs = LiveEventToNodes.Find(EventName))
	{
		for (const int32 NodeID : *LiveNodeIDs)
		{
			const FLiveNodeSignature* LiveSig = LiveNodeSignatures.Find(NodeID);
			if (!LiveSig)
			{
				continue;
			}
			if (!LiveSig->OwnerAssetKey.IsNone())
			{
				LiveAssetKeys.Add(LiveSig->OwnerAssetKey);
			}
			FEventSignatureConflict Source;
			Source.SourcePath = !LiveSig->OwnerAssetKey.IsNone()
				? LiveSig->OwnerAssetKey.ToString()
				: FString::Printf(TEXT("LiveNode#%d"), NodeID);
			Source.TypeInfo = LiveSig->TypeInfo;
			OutSources.Add(MoveTemp(Source));
		}
	}

	if (const TMap<FName, FEventTypeInfo>* PersistedSources = PersistedEventSources.Find(EventName))
	{
		for (const TPair<FName, FEventTypeInfo>& AssetPair : *PersistedSources)
		{
			if (LiveAssetKeys.Contains(AssetPair.Key))
			{
				continue;
			}
			FEventSignatureConflict Source;
			Source.SourcePath = AssetPair.Key.ToString();
			Source.TypeInfo = AssetPair.Value;
			OutSources.Add(MoveTemp(Source));
		}
	}

	if (const FEventTypeInfo* NativeInfo = NativeEventSignatures.Find(EventName))
	{
		FEventSignatureConflict Source;
		Source.SourcePath = TEXT("Native(C++)");
		Source.TypeInfo = *NativeInfo;
		OutSources.Add(MoveTemp(Source));
	}

	if (OutSources.Num() <= 1)
	{
		return false;
	}

	const FEventTypeInfo& FirstSig = OutSources[0].TypeInfo;
	for (int32 i = 1; i < OutSources.Num(); ++i)
	{
		if (!AreEventSignaturesCompatible(OutSources[i].TypeInfo, FirstSig))
		{
			return true;
		}
	}
	return false;
}

bool FGameEventTypeManager::ValidateAllEventSignatures(TArray<FString>& OutConflictReports) const
{
	OutConflictReports.Empty();

	TSet<FString> AllEventNames;
	{
		FScopeLock Lock(&RegistryCriticalSection);
		for (const TPair<FString, TSet<int32>>& Pair : LiveEventToNodes)
		{
			if (Pair.Value.Num() > 0)
			{
				AllEventNames.Add(Pair.Key);
			}
		}
		for (const TPair<FString, TMap<FName, FEventTypeInfo>>& Pair : PersistedEventSources)
		{
			if (Pair.Value.Num() > 0)
			{
				AllEventNames.Add(Pair.Key);
			}
		}
		for (const TPair<FString, FEventTypeInfo>& Pair : NativeEventSignatures)
		{
			AllEventNames.Add(Pair.Key);
		}
	}

	for (const FString& EventName : AllEventNames)
	{
		TArray<FEventSignatureConflict> Sources;
		if (HasAnyEventSignatureConflict(EventName, Sources))
		{
			TArray<FString> SourceStrs;
			SourceStrs.Reserve(Sources.Num());
			for (const FEventSignatureConflict& Src : Sources)
			{
				SourceStrs.Add(FString::Printf(TEXT("%s (%s)"), *Src.SourcePath, *Src.TypeInfo.ToString()));
			}
			OutConflictReports.Add(FString::Printf(TEXT("Event[%s]: %s"), *EventName, *FString::Join(SourceStrs, TEXT(" vs "))));
		}
	}

	return OutConflictReports.Num() == 0;
}

void FGameEventTypeManager::ClearNativeEventSignatures()
{
	FScopeLock Lock(&RegistryCriticalSection);
	NativeEventSignatures.Empty();
	ObservedNativeRawSignatureCache.Empty();
}

void FGameEventTypeManager::HandleNativeEventSignatureObserved(const FString& EventName, TArrayView<const FProperty* const> ParamProperties)
{
	if (EventName.IsEmpty())
	{
		return;
	}

	// 热路径 O(1) 指针哈希去重：同一事件以相同 C++ 参数签名重复 SendEvent 时，直接跳过反射解析与加锁
	uint64 RawHash = static_cast<uint64>(ParamProperties.Num()) * 0x9E3779B97F4A7C15ULL;
	for (const FProperty* Prop : ParamProperties)
	{
		const uint64 PtrVal = reinterpret_cast<uint64>(Prop);
		RawHash ^= PtrVal + 0x9E3779B97F4A7C15ULL + (RawHash << 6) + (RawHash >> 2);
	}

	if (const uint64* CachedHash = ObservedNativeRawSignatureCache.Find(EventName))
	{
		if (*CachedHash == RawHash)
		{
			return;
		}
	}
	ObservedNativeRawSignatureCache.Add(EventName, RawHash);

	FEventTypeInfo TypeInfo;
	for (const FProperty* Prop : ParamProperties)
	{
		if (Prop)
		{
			AddTypeInfoFromProperty(const_cast<FProperty*>(Prop), TypeInfo);
		}
	}
	NormalizeEventTypeInfo(TypeInfo);

	bool bChanged = false;
	{
		FScopeLock Lock(&RegistryCriticalSection);
		const FEventTypeInfo* Existing = NativeEventSignatures.Find(EventName);
		if (!Existing || !AreEventSignaturesCompatible(*Existing, TypeInfo))
		{
			NativeEventSignatures.Add(EventName, MoveTemp(TypeInfo));
			// 仅当蓝图侧尚未注册该事件时推送通知，让蓝图 SendEvent 自动推导 C++ 事件参数
			bChanged = !TypeRegistry.IsEventRegistered(EventName) && !PersistedEventSources.Contains(EventName);
		}
	}

	if (bChanged)
	{
		StartEventTypeNotify(EventName);
	}
}

bool FGameEventTypeManager::AreEventSignaturesCompatible(const FEventTypeInfo& A, const FEventTypeInfo& B)
{
	if (A.Parameters.Num() != B.Parameters.Num())
	{
		return false;
	}

	for (int32 i = 0; i < A.Parameters.Num(); ++i)
	{
		const FEventParameterInfo& ParamA = A.Parameters[i];
		const FEventParameterInfo& ParamB = B.Parameters[i];
		if (ParamA == ParamB)
		{
			continue;
		}

		// 允许非容器标量 float (C++) 与 double (UE5 蓝图默认实数) 互通，不误报冲突
		const bool bBothScalarReal =
			ParamA.ContainerType == EPinContainerType::None &&
			ParamB.ContainerType == EPinContainerType::None &&
			ParamA.PinCategory == UEdGraphSchema_K2::PC_Real &&
			ParamB.PinCategory == UEdGraphSchema_K2::PC_Real;
		if (bBothScalarReal)
		{
			continue;
		}

		return false;
	}
	return true;
}

bool FGameEventTypeManager::RefreshLiveEventEntryLocked(const FString& EventName)
{
	if (EventName.IsEmpty())
	{
		return false;
	}

	// 通过倒排索引 O(1) 检查是否仍有其他活跃 AddListener 节点持有该事件名
	if (const TSet<int32>* NodeSet = LiveEventToNodes.Find(EventName))
	{
		for (const int32 NodeID : *NodeSet)
		{
			if (const FLiveNodeSignature* LiveSig = LiveNodeSignatures.Find(NodeID))
			{
				const FEventTypeInfo* Existing = TypeRegistry.GetEventTypeInfo(EventName);
				const bool bChanged = !Existing || (*Existing != LiveSig->TypeInfo);
				TypeRegistry.RegisterEventType(EventName, LiveSig->TypeInfo);
				return bChanged;
			}
		}
	}

	const bool bExisted = TypeRegistry.IsEventRegistered(EventName);
	TypeRegistry.UnregisterEventType(EventName);
	return bExisted;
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
		else if (const TMap<FName, FEventTypeInfo>* PersistedSources = PersistedEventSources.Find(EventName))
		{
			if (PersistedSources->Num() > 0)
			{
				OutTypeInfo = PersistedSources->CreateConstIterator()->Value;
				bFound = true;
			}
		}
		else if (const FEventTypeInfo* NativeTypeInfo = NativeEventSignatures.Find(EventName))
		{
			OutTypeInfo = *NativeTypeInfo;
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
	if (TypeRegistry.IsEventRegistered(EventName))
	{
		return true;
	}
	const TMap<FName, FEventTypeInfo>* PersistedSources = PersistedEventSources.Find(EventName);
	if (PersistedSources != nullptr && PersistedSources->Num() > 0)
	{
		return true;
	}
	return NativeEventSignatures.Contains(EventName);
}

void FGameEventTypeManager::UnregisterEventType(const FString& EventName)
{
	FScopeLock Lock(&RegistryCriticalSection);
	TypeRegistry.UnregisterEventType(EventName);
}

void FGameEventTypeManager::ClearAllEventTypes()
{
	FScopeLock Lock(&RegistryCriticalSection);
	LiveNodeSignatures.Empty();
	LiveEventToNodes.Empty();
	NativeEventSignatures.Empty();
	ObservedNativeRawSignatureCache.Empty();
	TypeRegistry.ClearAll();
}

TArray<FString> FGameEventTypeManager::GetAllRegisteredEventNames() const
{
	FScopeLock Lock(&RegistryCriticalSection);

	TSet<FString> UniqueNames;
	for (const TPair<FString, TMap<FName, FEventTypeInfo>>& Pair : PersistedEventSources)
	{
		if (Pair.Value.Num() > 0)
		{
			UniqueNames.Add(Pair.Key);
		}
	}
	for (const TPair<FString, FEventTypeInfo>& Pair : TypeRegistry.EventTypes)
	{
		UniqueNames.Add(Pair.Key);
	}
	for (const TPair<FString, FEventTypeInfo>& Pair : NativeEventSignatures)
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

bool FGameEventTypeManager::AnalyzeAndRegisterNodeFunctionType(const int32 NodeUniqueID, const FString& EventName, const UClass* Receiver, const FString& FunctionName, const FName OwnerAssetKey)
{
	if (EventName.IsEmpty() || !Receiver || FunctionName.IsEmpty())
	{
		UnregisterNodeEventType(NodeUniqueID);
		return false;
	}

	FEventTypeInfo TypeInfo;
	if (AnalyzeFunctionSignature(Receiver, FunctionName, TypeInfo))
	{
		RegisterNodeEventType(NodeUniqueID, EventName, TypeInfo, OwnerAssetKey);
		UE_LOG_GAS_INFO(TEXT("Event[%s] - Auto-registered node[%d] function type [%s::%s] -> [%s]"),
		                *EventName,
		                NodeUniqueID,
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

		// 记录刷新前每个事件的代表签名，用于增量通知真正变化的事件
		TMap<FString, FEventTypeInfo> OldRepresentativeMap;
		OldRepresentativeMap.Reserve(PersistedEventSources.Num());
		for (const TPair<FString, TMap<FName, FEventTypeInfo>>& Pair : PersistedEventSources)
		{
			if (Pair.Value.Num() > 0)
			{
				OldRepresentativeMap.Add(Pair.Key, Pair.Value.CreateConstIterator()->Value);
			}
		}

		AssetEventSignatures.Empty();
		PersistedEventSources.Empty();

		for (const FAssetData& AssetData : TaggedAssets)
		{
			FString JsonTagValue;
			if (AssetData.GetTagValue<FString>(EventSignaturesAssetTagName, JsonTagValue) && !JsonTagValue.IsEmpty())
			{
				TMap<FString, FEventTypeInfo> ParsedSignatures;
				if (DeserializeEventSignaturesFromJson(JsonTagValue, ParsedSignatures) && ParsedSignatures.Num() > 0)
				{
					const FName AssetKey(*AssetData.GetSoftObjectPath().ToString());
					for (const TPair<FString, FEventTypeInfo>& EventPair : ParsedSignatures)
					{
						TMap<FName, FEventTypeInfo>& Sources = PersistedEventSources.FindOrAdd(EventPair.Key);
						if (Sources.Num() > 0)
						{
							const auto FirstIt = Sources.CreateConstIterator();
							if (FirstIt->Value != EventPair.Value)
							{
								UE_LOG(LogGameEventNode, Warning,
								       TEXT("GameEvent[%s] has conflicting signatures across Blueprint assets: '%s' (%s) vs '%s' (%s)."),
								       *EventPair.Key,
								       *FirstIt->Key.ToString(), *FirstIt->Value.ToString(),
								       *AssetKey.ToString(), *EventPair.Value.ToString());
							}
						}
						Sources.Add(AssetKey, EventPair.Value);
					}
					AssetEventSignatures.Add(AssetKey, MoveTemp(ParsedSignatures));
				}
			}
		}

		for (const TPair<FString, TMap<FName, FEventTypeInfo>>& Pair : PersistedEventSources)
		{
			if (Pair.Value.Num() > 0)
			{
				const FEventTypeInfo& NewInfo = Pair.Value.CreateConstIterator()->Value;
				const FEventTypeInfo* OldInfo = OldRepresentativeMap.Find(Pair.Key);
				if (!OldInfo || *OldInfo != NewInfo)
				{
					ChangedEvents.Add(Pair.Key);
				}
			}
		}
		for (const TPair<FString, FEventTypeInfo>& OldPair : OldRepresentativeMap)
		{
			if (!PersistedEventSources.Contains(OldPair.Key))
			{
				ChangedEvents.Add(OldPair.Key);
			}
		}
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

	// 递归扫描图及其折叠子图（SubGraphs），确保折叠节点与宏图内的 AddListener 也能被持久化索引
	TFunction<void(const UEdGraph*)> ScanSingleGraph = [&BlueprintEventSignatures, &ScanSingleGraph](const UEdGraph* Graph)
	{
		if (!Graph)
		{
			return;
		}
		for (const UEdGraphNode* Node : Graph->Nodes)
		{
			if (const UK2Node_AddListener* AddListenerNode = Cast<UK2Node_AddListener>(Node))
			{
				FString EventName;
				FEventTypeInfo TypeInfo;
				if (AddListenerNode->ExtractEventSignature(EventName, TypeInfo) && !EventName.IsEmpty())
				{
					NormalizeEventTypeInfo(TypeInfo);
					BlueprintEventSignatures.Add(EventName, MoveTemp(TypeInfo));
				}
			}
		}
		for (const UEdGraph* SubGraph : Graph->SubGraphs)
		{
			ScanSingleGraph(SubGraph);
		}
	};

	auto ScanGraphs = [&ScanSingleGraph](const TArray<TObjectPtr<UEdGraph>>& Graphs)
	{
		for (const UEdGraph* Graph : Graphs)
		{
			ScanSingleGraph(Graph);
		}
	};

	ScanGraphs(Blueprint->UbergraphPages);
	ScanGraphs(Blueprint->FunctionGraphs);
	ScanGraphs(Blueprint->MacroGraphs);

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

	TMap<FString, FEventTypeInfo> ParsedSignatures;
	if (bHasTag)
	{
		DeserializeEventSignaturesFromJson(JsonTagValue, ParsedSignatures);
	}

	TSet<FString> ChangedEvents;
	{
		FScopeLock Lock(&RegistryCriticalSection);
		UpdateAssetSignaturesLocked(AssetKey, MoveTemp(ParsedSignatures), &ChangedEvents);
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
	{
		FScopeLock Lock(&RegistryCriticalSection);
		UpdateAssetSignaturesLocked(AssetKey, TMap<FString, FEventTypeInfo>(), &ChangedEvents);
	}

	if (bNotifyListeners)
	{
		for (const FString& EventName : ChangedEvents)
		{
			StartEventTypeNotify(EventName);
		}
	}
}

void FGameEventTypeManager::UpdateAssetSignaturesLocked(
	const FName AssetKey,
	TMap<FString, FEventTypeInfo>&& NewSignatures,
	TSet<FString>* OutChangedEvents)
{
	TMap<FString, FEventTypeInfo> OldSignatures;
	const bool bHadOld = AssetEventSignatures.RemoveAndCopyValue(AssetKey, OldSignatures);
	if (!bHadOld && NewSignatures.Num() == 0)
	{
		return;
	}

	// 仅对当前单个资产涉及的事件名增量更新倒排索引，复杂度 O(k_events_in_asset)
	for (const TPair<FString, FEventTypeInfo>& OldPair : OldSignatures)
	{
		if (TMap<FName, FEventTypeInfo>* Sources = PersistedEventSources.Find(OldPair.Key))
		{
			Sources->Remove(AssetKey);
			if (Sources->Num() == 0)
			{
				PersistedEventSources.Remove(OldPair.Key);
			}
		}
		if (OutChangedEvents)
		{
			const FEventTypeInfo* NewInfo = NewSignatures.Find(OldPair.Key);
			if (!NewInfo || *NewInfo != OldPair.Value)
			{
				OutChangedEvents->Add(OldPair.Key);
			}
		}
	}

	if (NewSignatures.Num() > 0)
	{
		for (const TPair<FString, FEventTypeInfo>& NewPair : NewSignatures)
		{
			TMap<FName, FEventTypeInfo>& Sources = PersistedEventSources.FindOrAdd(NewPair.Key);
			if (Sources.Num() > 0)
			{
				const auto FirstIt = Sources.CreateConstIterator();
				if (FirstIt->Value != NewPair.Value)
				{
					UE_LOG(LogGameEventNode, Warning,
					       TEXT("GameEvent[%s] has conflicting signatures across Blueprint assets: '%s' (%s) vs '%s' (%s)."),
					       *NewPair.Key,
					       *FirstIt->Key.ToString(), *FirstIt->Value.ToString(),
					       *AssetKey.ToString(), *NewPair.Value.ToString());
				}
			}
			Sources.Add(AssetKey, NewPair.Value);

			if (OutChangedEvents)
			{
				const FEventTypeInfo* OldInfo = OldSignatures.Find(NewPair.Key);
				if (!OldInfo || *OldInfo != NewPair.Value)
				{
					OutChangedEvents->Add(NewPair.Key);
				}
			}
		}
		AssetEventSignatures.Add(AssetKey, MoveTemp(NewSignatures));
	}
}
