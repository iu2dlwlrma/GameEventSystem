#include "K2Node/K2Node_AddListener.h"
#include "KismetCompiler.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "GameEventBlueprintLibrary.h"
#include "GameEventNodeTypes.h"
#include "K2Node_Variable.h"
#include "GameEventNodeLog.h"
#include "GameEventNodeUtils.h"
#include "GameEventTypeManager.h"
#include "K2Node_CreateDelegate.h"
#include "Engine/Engine.h"
#include "TimerManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "K2Node_CallArrayFunction.h"
#include "Kismet/KismetArrayLibrary.h"
#include "ToolMenu.h"

#define LOCTEXT_NAMESPACE "UK2Node_AddListener"

struct FK2Node_AddListenerPinName
{
	static const FName FunctionNamePinName;
	static const FName EventBindTypePinName;
	static const FName DelegatePinName;
	static const FName DataTypePinName;
};

const FName FK2Node_AddListenerPinName::FunctionNamePinName(TEXT("FunctionName"));
const FName FK2Node_AddListenerPinName::EventBindTypePinName(TEXT("EventBindType"));
const FName FK2Node_AddListenerPinName::DelegatePinName(TEXT("Delegate"));
const FName FK2Node_AddListenerPinName::DataTypePinName(TEXT("DataType"));

namespace
{
	bool IsDataTypePinName(const FName PinName)
	{
		if (PinName == FK2Node_AddListenerPinName::DataTypePinName)
		{
			return true;
		}
		const FString PinNameStr = PinName.ToString();
		const FString PrefixStr = FK2Node_AddListenerPinName::DataTypePinName.ToString();
		if (PinNameStr.StartsWith(PrefixStr) && PinNameStr.Len() > PrefixStr.Len())
		{
			return PinNameStr.Mid(PrefixStr.Len()).IsNumeric();
		}
		return false;
	}
}

#pragma region Overrides

void UK2Node_AddListener::AllocateDefaultPins()
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	Super::AllocateDefaultPins();

	CreatePin(EGPD_Input, UEdGraphSchema_K2::PC_Exec, UEdGraphSchema_K2::PN_Execute);
	CreatePin(EGPD_Output, UEdGraphSchema_K2::PC_Exec, UEdGraphSchema_K2::PN_Then);

	UEdGraphPin* SelfPin = CreatePin(EGPD_Input, UEdGraphSchema_K2::PC_Object, UObject::StaticClass(), UEdGraphSchema_K2::PN_Self);
	SelfPin->PinFriendlyName = NSLOCTEXT("GameEventNode", "Target", "Target");
	SelfPin->PinToolTip = NSLOCTEXT("GameEventNode", "Target_Tooltip", "Target object for listening").ToString();

	UEdGraphPin* EventBindTypePin = CreatePin(EGPD_Input, UEdGraphSchema_K2::PC_Byte, StaticEnum<EEventBindType>(), FK2Node_AddListenerPinName::EventBindTypePinName);
	EventBindTypePin->DefaultValue = StaticEnum<EEventBindType>()->GetNameStringByValue(static_cast<int64>(EEventBindType::FunctionName));
	EventBindTypePin->PinToolTip = NSLOCTEXT("GameEventNode", "BindType_Tooltip", "Binding type: Function name or Delegate").ToString();

	UEdGraphPin* FunctionNamePin = CreatePin(EGPD_Input, UEdGraphSchema_K2::PC_String, FK2Node_AddListenerPinName::FunctionNamePinName);
	FunctionNamePin->PinToolTip = NSLOCTEXT("GameEventNode", "FunctionName_Tooltip", "Target object's function name").ToString();

	UEdGraphPin* DelegatePin = CreatePin(EGPD_Input, UEdGraphSchema_K2::PC_Delegate, FK2Node_AddListenerPinName::DelegatePinName);
	DelegatePin->PinToolTip = NSLOCTEXT("GameEventNode", "Delegate_Tooltip", "Delegate to bind").ToString();

	// Create standard event identifier pins before EventBindTypePin (Difference = 3)
	CreateEventIdentifierPins(3);

	if (UEdGraphPin* EventIdTypePin = GetEventIdTypePin())
	{
		EventIdTypePin->DefaultValue = StaticEnum<EEventIdType>()->GetNameStringByValue(static_cast<int64>(EEventIdType::TagBased));
		EventIdTypePin->PinToolTip = NSLOCTEXT("GameEventNode", "EventIdType_Tooltip", "Event ID type: String or GameplayTag").ToString();
	}

	if (UEdGraphPin* EventTagPin = GetEventTagPin())
	{
		EventTagPin->PinToolTip = NSLOCTEXT("GameEventNode", "EventTag_Tooltip", "Event name to register").ToString();
	}

	if (UEdGraphPin* EventStringPin = GetEventStringPin())
	{
		EventStringPin->PinToolTip = NSLOCTEXT("GameEventNode", "EventString_Tooltip", "Event name to register").ToString();
	}
}

FText UK2Node_AddListener::GetTooltipText() const
{
	return FText::Format(NSLOCTEXT("GameEventNode", "AddListener_Tooltip", "Add a listener to the game event system. 【{0}】"), FText::FromName(GetFName()));
}

FText UK2Node_AddListener::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	return NSLOCTEXT("GameEventNode", "AddListener_Title", "Add Listener");
}

FText UK2Node_AddListener::GetKeywords() const
{
	return FText::Format(NSLOCTEXT("GameEventNode", "AddListener_Keywords", "{0} addevent add listener addlistener bind subscribe register hook attach"),
	                     Super::GetKeywords());
}

void UK2Node_AddListener::ReallocatePinsDuringReconstruction(TArray<UEdGraphPin*>& OldPins)
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	AllocateDefaultPins();

	for (UEdGraphPin* OldPin : OldPins)
	{
		if (OldPin && IsDataTypePinName(OldPin->PinName))
		{
			UEdGraphPin* NewPin = CreatePin(EGPD_Input, UEdGraphSchema_K2::PC_Boolean, OldPin->PinName);
			NewPin->PinType = OldPin->PinType;
			NewPin->DefaultObject = OldPin->DefaultObject;
			NewPin->DefaultTextValue = OldPin->DefaultTextValue;
			NewPin->DefaultValue = OldPin->DefaultValue;
			NewPin->bNotConnectable = true;
		}
	}

	RestoreSplitPins(OldPins);
}

void UK2Node_AddListener::PostReconstructNode()
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	Super::PostReconstructNode();

	UpdateEventSignature();
}

void UK2Node_AddListener::ExpandNode(FKismetCompilerContext& CompilerContext, UEdGraph* SourceGraph)
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	Super::ExpandNode(CompilerContext, SourceGraph);

	static const FName WorldContextObjectParamName(TEXT("WorldContextObject"));
	static const FName EventNameParamName(TEXT("EventName"));
	static const FName FunctionNameParamName(TEXT("FunctionName"));

	UEdGraphPin* ExecPin = GetExecPin();
	UEdGraphPin* ThenPin = GetThenPin();
	UEdGraphPin* SelfPin = GetSelfPin();
	UEdGraphPin* FunctionNamePin = GetFunctionNamePin();

	if (!ExecPin || !ThenPin || !SelfPin || !FunctionNamePin)
	{
		CompilerContext.MessageLog.Error(*NSLOCTEXT("GameEventNode", "InvalidPins", "Invalid pins in @@").ToString(), this);
		return;
	}

	const bool bIsDelegate = UGameEventNodeUtils::IsDelegateMode(GetBindTypePin());

	// 跨蓝图签名一致性强校验：无论 Delegate 还是 FunctionName 模式，发现其他蓝图（含磁盘未打开资产）签名冲突时直接编译报错并列出冲突蓝图路径
	{
		FString LocalEventName;
		FEventTypeInfo LocalTypeInfo;
		if (ExtractEventSignature(LocalEventName, LocalTypeInfo) && !LocalEventName.IsEmpty())
		{
			TArray<FEventSignatureConflict> Conflicts;
			if (FGameEventTypeManager::Get()->FindEventSignatureConflicts(
				    LocalEventName, LocalTypeInfo, Conflicts, GetUniqueID(), GetOwnerBlueprintAssetKey()))
			{
				TArray<FString> ConflictDetails;
				ConflictDetails.Reserve(Conflicts.Num());
				for (const FEventSignatureConflict& Conflict : Conflicts)
				{
					ConflictDetails.Add(FString::Printf(TEXT("%s (%s)"), *Conflict.SourcePath, *Conflict.TypeInfo.ToString()));
				}
				const FString ConflictErrorText = FString::Printf(
					TEXT("GameEvent[%s] signature conflict! Current node is [%s], but conflicts with: %s. Please align all listener Blueprints! @@"),
					*LocalEventName, *LocalTypeInfo.ToString(), *FString::Join(ConflictDetails, TEXT(", ")));
				CompilerContext.MessageLog.Error(*ConflictErrorText, this);
				BreakAllNodeLinks();
				return;
			}
		}
	}

	FName CallFuncName;
	UK2Node_CallFunction* CallFuncNode = CompilerContext.SpawnIntermediateNode<UK2Node_CallFunction>(this, SourceGraph);

	if (bIsDelegate)
	{
		CallFuncName = GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, AddListener_ByDelegate);
	}
	else
	{
		if (!AnalyzeFunctionAndRegisterEventType())
		{
			CompilerContext.MessageLog.Error(*NSLOCTEXT("GameEventNode", "InvalidFunction", "Cannot analyze function signature ! @@").ToString(), this);
			return;
		}
		if (!CheckFunctionParamCount())
		{
			CompilerContext.MessageLog.Error(*NSLOCTEXT("GameEventNode", "CheckFunctionParamCount", "function too many parameters ! @@").ToString(), this);
			return;
		}

		CallFuncName = GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, AddListener_ByFuncName);
	}

	if (!CallFuncName.IsNone())
	{
		CallFuncNode->FunctionReference.SetExternalMember(CallFuncName, UGameEventBlueprintLibrary::StaticClass());
		CallFuncNode->AllocateDefaultPins();

		UEdGraphPin* WorldContextObjectParam = CallFuncNode->FindPinChecked(WorldContextObjectParamName);
		UEdGraphPin* EventNameParam = CallFuncNode->FindPinChecked(EventNameParamName);

		if (bIsDelegate)
		{
			HandleDelegateExpansion(CallFuncNode, CompilerContext, SourceGraph);
		}
		else
		{
			UEdGraphPin* FunctionNameParam = CallFuncNode->FindPinChecked(FunctionNameParamName);
			CompilerContext.MovePinLinksToIntermediate(*FunctionNamePin, *FunctionNameParam);
		}

		ConnectEventNameWithTagConversion(CompilerContext, SourceGraph, EventNameParam);

		CompilerContext.MovePinLinksToIntermediate(*SelfPin, *WorldContextObjectParam);
		CompilerContext.MovePinLinksToIntermediate(*ExecPin, *CallFuncNode->GetExecPin());
		CompilerContext.MovePinLinksToIntermediate(*ThenPin, *CallFuncNode->GetThenPin());
	}

	BreakAllNodeLinks();
}

void UK2Node_AddListener::PinConnectionListChanged(UEdGraphPin* Pin)
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	Super::PinConnectionListChanged(Pin);

	if (!Pin || !IsValid(this))
	{
		return;
	}

	if (Pin == GetDelegatePin())
	{
		UpdateCustomEventSignatureFromDataType();
	}
	else if (Pin == GetSelfPin())
	{
		UpdateEventSignature();
	}
}

void UK2Node_AddListener::PinDefaultValueChanged(UEdGraphPin* Pin)
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	Super::PinDefaultValueChanged(Pin);

	if (!Pin)
	{
		return;
	}

	const bool bIsDataTypePin = IsDataTypePinName(Pin->PinName);

	if (Pin->PinName == FGameEventBasePinNames::EventIdTypePinName ||
	    Pin->PinName == FGameEventBasePinNames::EventTagPinName ||
	    Pin->PinName == FGameEventBasePinNames::EventStringPinName ||
	    Pin->PinName == FK2Node_AddListenerPinName::EventBindTypePinName ||
	    Pin->PinName == FK2Node_AddListenerPinName::FunctionNamePinName ||
	    bIsDataTypePin)
	{
		UpdateEventSignature();
	}
}

void UK2Node_AddListener::PinTypeChanged(UEdGraphPin* Pin)
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	Super::PinTypeChanged(Pin);

	if (!Pin)
	{
		return;
	}

	if (IsDataTypePinName(Pin->PinName))
	{
		UpdateEventSignature();
	}

	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
}

void UK2Node_AddListener::DestroyNode()
{
	UnregisterEventSignature();
	Super::DestroyNode();
}

void UK2Node_AddListener::BeginDestroy()
{
	UnregisterEventSignature();
	Super::BeginDestroy();
}

void UK2Node_AddListener::GetNodeContextMenuActions(UToolMenu* Menu, UGraphNodeContextMenuContext* Context) const
{
	Super::GetNodeContextMenuActions(Menu, Context);

	if (!Context || !Context->Node || !UGameEventNodeUtils::IsDelegateMode(GetBindTypePin()))
	{
		return;
	}

	const FName SectionName = TEXT("EdGraphSchemaPinActions");
	FToolMenuSection& Section = Menu->FindOrAddSection(SectionName);

	bool bIsShowMenu = false;

	if (Context->Pin)
	{
		if (Context->Pin->PinName == FK2Node_AddListenerPinName::DelegatePinName || IsDataTypePinName(Context->Pin->PinName))
		{
			bIsShowMenu = true;
		}
	}

	if (bIsShowMenu)
	{
		if (GetDataTypePinCount() < GlobalConfig.MaxParameterNum)
		{
			Section.AddMenuEntry(
				TEXT("AddDataTypePin"),
				NSLOCTEXT("GameEventNode", "AddDataTypePin", "Add Data Type Pin"),
				NSLOCTEXT("GameEventNode", "AddDataTypePinTooltip", "Adds a Data Type pin to specify the delegate parameter type"),
				FSlateIcon(),
				FExecuteAction::CreateUObject(const_cast<UK2Node_AddListener*>(this), &UK2Node_AddListener::AddDataTypePinAtIndex, -1)
			);
		}
		if (GetDataTypePinCount() >= 1)
		{
			Section.AddMenuEntry(
				TEXT("RemoveDataTypePin"),
				NSLOCTEXT("GameEventNode", "RemoveDataTypePin", "Remove Last Data Type Pin"),
				NSLOCTEXT("GameEventNode", "RemoveDataTypePinTooltip", "Removes the last Data Type pin"),
				FSlateIcon(),
				FExecuteAction::CreateUObject(const_cast<UK2Node_AddListener*>(this), &UK2Node_AddListener::RemoveDataTypePinAtIndex, -1)
			);
		}
		Section.AddMenuEntry(
			TEXT("SyncSignatureFromEvent"),
			NSLOCTEXT("GameEventNode", "SyncSignatureFromEvent", "Sync Signature from Event Cache"),
			NSLOCTEXT("GameEventNode", "SyncSignatureFromEventTooltip", "Synchronizes Data Type pins to match the registered signature for this event"),
			FSlateIcon(),
			FExecuteAction::CreateLambda([WeakThis = TWeakObjectPtr<UK2Node_AddListener>(const_cast<UK2Node_AddListener*>(this))]()
			{
				if (UK2Node_AddListener* Self = WeakThis.Get(); Self && IsValid(Self))
				{
					Self->SyncDataTypePinsFromRegisteredEvent();
				}
			})
		);
	}
}

bool UK2Node_AddListener::SyncDataTypePinsFromRegisteredEvent()
{
	if (!UGameEventNodeUtils::IsDelegateMode(GetBindTypePin()))
	{
		return false;
	}

	const FString EventName = GetCurrentEventName();
	if (EventName.IsEmpty())
	{
		return false;
	}

	FEventTypeInfo TargetTypeInfo;
	if (!FGameEventTypeManager::Get()->GetEventTypeInfo(EventName, TargetTypeInfo))
	{
		return false;
	}

	const TArray<UEdGraphPin*> ExistingDataPins = GetAllDataTypePins();
	for (UEdGraphPin* OldPin : ExistingDataPins)
	{
		if (OldPin)
		{
			Pins.Remove(OldPin);
			DestroyPin(OldPin);
		}
	}

	const int32 ParamCount = FMath::Min(TargetTypeInfo.GetParameterCount(), GlobalConfig.MaxParameterNum);
	for (int32 i = 0; i < ParamCount; ++i)
	{
		if (const FEventParameterInfo* ParamInfo = TargetTypeInfo.GetParameterInfo(i))
		{
			const FName PinName = UGameEventNodeUtils::GetMultiParameterPinName(FK2Node_AddListenerPinName::DataTypePinName, i);
			UEdGraphPin* NewPin = CreatePin(EGPD_Input, ParamInfo->PinCategory, PinName);
			NewPin->PinType.PinCategory = ParamInfo->PinCategory;
			NewPin->PinType.PinSubCategory = ParamInfo->PinSubCategory;
			NewPin->PinType.PinSubCategoryObject = UGameEventNodeUtils::CanonicalizeSubCategoryObject(ParamInfo->PinSubCategoryObject.Get());
			NewPin->PinType.PinValueType = ParamInfo->PinValueType;
			if (ParamInfo->IsMap())
			{
				NewPin->PinType.PinValueType.TerminalSubCategoryObject =
					UGameEventNodeUtils::CanonicalizeSubCategoryObject(ParamInfo->PinValueType.TerminalSubCategoryObject.Get());
			}
			NewPin->PinType.ContainerType = ParamInfo->ContainerType;
			NewPin->bNotConnectable = true;
		}
	}

	UpdateEventSignature();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
	return true;
}

FName UK2Node_AddListener::GetOwnerBlueprintAssetKey() const
{
	if (const UBlueprint* Blueprint = FBlueprintEditorUtils::FindBlueprintForNode(this))
	{
		return FName(*FSoftObjectPath(Blueprint).ToString());
	}
	return NAME_None;
}

#pragma endregion Overrides

UClass* UK2Node_AddListener::ResolveTargetClassForFunction() const
{
	UClass* TargetClass = nullptr;
	UEdGraphPin* SelfPin = GetSelfPin();

	if (SelfPin && SelfPin->LinkedTo.Num() > 0)
	{
		UEdGraphPin* ConnectedPin = SelfPin->LinkedTo[0];
		if (ConnectedPin && ConnectedPin->PinType.PinCategory == UEdGraphSchema_K2::PC_Object)
		{
			TargetClass = Cast<UClass>(ConnectedPin->PinType.PinSubCategoryObject.Get());
		}

		const UEdGraphPin* UsePin = FBlueprintEditorUtils::FindFirstCompilerRelevantLinkedPin(ConnectedPin);
		if (!TargetClass && UsePin)
		{
			if (const UK2Node_Variable* VarNode = Cast<UK2Node_Variable>(UsePin->GetOwningNode()))
			{
				if (FProperty* Property = VarNode->GetPropertyForVariable())
				{
					if (const FObjectProperty* ObjProp = CastField<FObjectProperty>(Property))
					{
						TargetClass = ObjProp->PropertyClass;
					}
				}
			}
		}
	}
	else if (SelfPin && SelfPin->PinType.PinCategory == UEdGraphSchema_K2::PC_Object)
	{
		if (const UBlueprint* Blueprint = FBlueprintEditorUtils::FindBlueprintForNode(this))
		{
			TargetClass = Blueprint->SkeletonGeneratedClass ? Blueprint->SkeletonGeneratedClass.Get() : Blueprint->GeneratedClass.Get();
		}
	}

	return TargetClass;
}

bool UK2Node_AddListener::ExtractEventSignature(FString& OutEventName, FEventTypeInfo& OutTypeInfo) const
{
	OutEventName = GetCurrentEventName();
	OutTypeInfo = FEventTypeInfo();

	if (OutEventName.IsEmpty())
	{
		return false;
	}

	if (UGameEventNodeUtils::IsDelegateMode(GetBindTypePin()))
	{
		const TArray<UEdGraphPin*> DataTypePins = GetAllDataTypePins();
		for (const UEdGraphPin* DataTypePin : DataTypePins)
		{
			if (DataTypePin)
			{
				OutTypeInfo.Parameters.Add(FEventParameterInfo(DataTypePin->PinType));
			}
		}
		FGameEventTypeManager::NormalizeEventTypeInfo(OutTypeInfo);
		return true;
	}

	const UEdGraphPin* FunctionNamePin = GetFunctionNamePin();
	if (!FunctionNamePin)
	{
		return false;
	}

	const FString FunctionName = FunctionNamePin->GetDefaultAsString();
	if (FunctionName.IsEmpty())
	{
		return false;
	}

	const UClass* TargetClass = ResolveTargetClassForFunction();
	if (!TargetClass)
	{
		return false;
	}

	return FGameEventTypeManager::AnalyzeFunctionSignature(TargetClass, FunctionName, OutTypeInfo);
}

bool UK2Node_AddListener::CheckUpdatePinCondition(const UEdGraphPin* Pin) const
{
	return Super::CheckUpdatePinCondition(Pin) || (Pin && Pin->PinName == FK2Node_AddListenerPinName::EventBindTypePinName);
}

void UK2Node_AddListener::UpdatePinVisibility()
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	const bool bIsDelegate = UGameEventNodeUtils::IsDelegateMode(GetBindTypePin());
	UEdGraphPin* FunctionNamePin = GetFunctionNamePin();
	UEdGraphPin* DelegatePin = GetDelegatePin();
	if (FunctionNamePin && DelegatePin)
	{
		if (bIsDelegate)
		{
			UGameEventNodeUtils::ClearPinValue(FunctionNamePin);
			DelegatePin->bHidden = false;
		}
		else
		{
			UGameEventNodeUtils::ClearPinValue(DelegatePin);
			FunctionNamePin->bHidden = false;

			TArray<UEdGraphPin*> DataTypePins = GetAllDataTypePins();
			for (UEdGraphPin* DataTypePin : DataTypePins)
			{
				DataTypePin->bHidden = false;
				Pins.Remove(DataTypePin);
				DestroyPin(DataTypePin);
			}
		}
	}

	Super::UpdatePinVisibility();
}

void UK2Node_AddListener::UpdateEventSignature() const
{
	if (IsTemplate() || HasAnyFlags(RF_ClassDefaultObject))
	{
		return;
	}

	if (UGameEventNodeUtils::IsDelegateMode(GetBindTypePin()))
	{
		FString EventName;
		FEventTypeInfo TypeInfo;
		if (ExtractEventSignature(EventName, TypeInfo))
		{
			FGameEventTypeManager::Get()->RegisterNodeEventType(GetUniqueID(), EventName, TypeInfo, GetOwnerBlueprintAssetKey());
		}
		else
		{
			UnregisterEventSignature();
			UE_LOG_GAS_WARNING(TEXT("Event name is empty, skipping type analysis"));
		}

		UpdateCustomEventSignatureFromDataType();
		return;
	}

	AnalyzeFunctionAndRegisterEventType();
}

void UK2Node_AddListener::UnregisterEventSignature() const
{
	if (IsTemplate() || HasAnyFlags(RF_ClassDefaultObject))
	{
		return;
	}

	if (FGameEventTypeManager* Manager = FGameEventTypeManager::TryGet())
	{
		Manager->UnregisterNodeEventType(GetUniqueID());
	}
}

bool UK2Node_AddListener::AnalyzeFunctionAndRegisterEventType() const
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	const FString EventName = GetCurrentEventName();
	if (EventName.IsEmpty())
	{
		UnregisterEventSignature();
		UE_LOG_GAS_WARNING(TEXT("Event name is empty, skipping type analysis"));
		return false;
	}

	const UEdGraphPin* FunctionNamePin = GetFunctionNamePin();
	if (!FunctionNamePin || FunctionNamePin->GetDefaultAsString().IsEmpty())
	{
		UnregisterEventSignature();
		UE_LOG_GAS_WARNING(TEXT("Function name is empty, skipping type analysis"));
		return false;
	}

	const FString FunctionName = FunctionNamePin->GetDefaultAsString();
	UE_LOG_GAS_EDITOR(TEXT("Analyzing function '%s' for event '%s'"), *FunctionName, *EventName);

	UClass* TargetClass = ResolveTargetClassForFunction();
	if (!TargetClass)
	{
		UE_LOG_GAS_WARNING(TEXT("Event[%s] - Unable to resolve target class for function '%s'"), *EventName, *FunctionName);
		return false;
	}

	UE_LOG_GAS_EDITOR(TEXT("Final target class: %s, looking for function: %s"), *TargetClass->GetName(), *FunctionName);

	return FGameEventTypeManager::Get()->AnalyzeAndRegisterNodeFunctionType(GetUniqueID(), EventName, TargetClass, FunctionName, GetOwnerBlueprintAssetKey());
}

bool UK2Node_AddListener::CheckFunctionParamCount() const
{
	const FString EventName = GetCurrentEventName();
	if (EventName.IsEmpty())
	{
		UE_LOG_GAS_WARNING(TEXT("Event name is empty, skipping type analysis"));
		return false;
	}

	FEventTypeInfo TypeInfo;
	FGameEventTypeManager::Get()->GetEventTypeInfo(EventName, TypeInfo);

	return TypeInfo.GetParameterCount() <= GlobalConfig.MaxParameterNum;
}

void UK2Node_AddListener::UpdateCustomEventSignatureFromDataType() const
{
	if (UE::GetIsEditorLoadingPackage() || !GIsEditor || IsTemplate() || HasAnyFlags(RF_ClassDefaultObject))
	{
		return;
	}

	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	if (GEditor && UGameEventNodeUtils::IsDelegateMode(GetBindTypePin()))
	{
		TWeakObjectPtr<const UK2Node_AddListener> WeakThis(this);
		GEditor->GetTimerManager()->SetTimerForNextTick([WeakThis]()
		{
			const UK2Node_AddListener* Self = WeakThis.Get();
			if (!Self || !IsValid(Self))
			{
				return;
			}

			const UEdGraphPin* DelegatePin = Self->GetDelegatePin();
			if (!DelegatePin)
			{
				return;
			}

			for (UEdGraphPin* LinkedPin : DelegatePin->LinkedTo)
			{
				if (!LinkedPin)
				{
					continue;
				}
				const UEdGraphPin* UsePin = FBlueprintEditorUtils::FindFirstCompilerRelevantLinkedPin(LinkedPin);
				if (UsePin == nullptr)
				{
					continue;
				}
				if (UK2Node_CustomEvent* CustomEventNode = Cast<UK2Node_CustomEvent>(UsePin->GetOwningNode()))
				{
					if (IsValid(CustomEventNode))
					{
						TArray<UEdGraphPin*> DataTypePins = Self->GetAllDataTypePins();

						bool bNeedsUpdate = false;
						const int32 DataTypePinCount = DataTypePins.Num();

						if (CustomEventNode->UserDefinedPins.Num() != DataTypePinCount)
						{
							bNeedsUpdate = true;
						}
						else
						{
							for (int32 i = 0; i < CustomEventNode->UserDefinedPins.Num(); ++i)
							{
								const UEdGraphPin* DataTypePin = DataTypePins[i];
								const TSharedPtr<FUserPinInfo>& ExistingPin = CustomEventNode->UserDefinedPins[i];
								if (!ExistingPin.IsValid() || !DataTypePin || ExistingPin->PinType != DataTypePin->PinType)
								{
									bNeedsUpdate = true;
									break;
								}
							}
						}

						if (bNeedsUpdate)
						{
							CustomEventNode->UserDefinedPins.Empty();
							for (int32 i = 0; i < DataTypePins.Num(); ++i)
							{
								if (const UEdGraphPin* DataTypePin = DataTypePins[i])
								{
									const TSharedPtr<FUserPinInfo> NewParamPin = MakeShareable(new FUserPinInfo());
									NewParamPin->DesiredPinDirection = EGPD_Output;
									NewParamPin->PinName = i == 0 ? TEXT("Value") : *FString::Printf(TEXT("Value%d"), i);
									NewParamPin->PinType = DataTypePin->PinType;
									CustomEventNode->UserDefinedPins.Add(NewParamPin);
								}
							}

							CustomEventNode->ReconstructNode();
						}
					}
				}
			}
		});
	}
}

void UK2Node_AddListener::HandleDelegateExpansion(const UK2Node_CallFunction* CallFuncNode, FKismetCompilerContext& CompilerContext, UEdGraph* SourceGraph)
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	if (!CallFuncNode || !SourceGraph)
	{
		UE_LOG_GAS_WARNING(TEXT("HandleDelegateExpansion - CallFuncNode or SourceGraph is null"));
		return;
	}

	static const FName PropertyDelegateParamName(TEXT("PropertyDelegate"));
	UEdGraphPin* DelegateParam = CallFuncNode->FindPinChecked(PropertyDelegateParamName);
	if (!DelegateParam)
	{
		UE_LOG_GAS_WARNING(TEXT("HandleDelegateExpansion - DelegateParam is null"));
		return;
	}

	const UEdGraphPin* DelegatePin = GetDelegatePin();
	if (!DelegatePin || DelegatePin->LinkedTo.Num() == 0)
	{
		UE_LOG_GAS_WARNING(TEXT("HandleDelegateExpansion - DelegatePin is null or not connected"));
		return;
	}

	static const FName PropertyName = TEXT("Property");

	UK2Node_CustomEvent* WrapperEventNode = CompilerContext.SpawnIntermediateNode<UK2Node_CustomEvent>(this, SourceGraph);
	WrapperEventNode->CustomFunctionName = *FString::Printf(TEXT("%s_%s"), TEXT("WrapperEvent"), *CompilerContext.GetGuid(WrapperEventNode));
	WrapperEventNode->EventReference.SetExternalMember(WrapperEventNode->CustomFunctionName, GetBlueprintClassFromNode());

	TSharedPtr<FUserPinInfo> WrapperParamPin = MakeShareable(new FUserPinInfo());
	WrapperParamPin->PinName = PropertyName;
	WrapperParamPin->PinType.PinCategory = UEdGraphSchema_K2::PC_Struct;
	WrapperParamPin->PinType.PinSubCategoryObject = FPropertyContext::StaticStruct();
	WrapperParamPin->PinType.ContainerType = EPinContainerType::Array;
	WrapperParamPin->PinType.bIsReference = true;
	WrapperParamPin->PinType.bIsConst = true;
	WrapperParamPin->PinType.bIsWeakPointer = false;
	WrapperParamPin->DesiredPinDirection = EGPD_Output;

	WrapperEventNode->UserDefinedPins.Add(WrapperParamPin);
	WrapperEventNode->AllocateDefaultPins();

	CreateDataConversionNodes(CompilerContext, SourceGraph, WrapperEventNode);

	UEdGraphPin* WrapperDelegatePin = WrapperEventNode->FindPin(UK2Node_Event::DelegateOutputName);
	if (WrapperDelegatePin)
	{
		DelegateParam->MakeLinkTo(WrapperDelegatePin);
	}
}

void UK2Node_AddListener::CreateDataConversionNodes(FKismetCompilerContext& CompilerContext, UEdGraph* SourceGraph, const UK2Node_CustomEvent* WrapperEventNode)
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	const UEdGraphPin* DelegatePin = GetDelegatePin();
	if (!DelegatePin || DelegatePin->LinkedTo.Num() == 0)
	{
		return;
	}

	UEdGraphPin* LinkedPin = DelegatePin->LinkedTo[0];
	if (!LinkedPin)
	{
		return;
	}

	const UFunction* FoundFunction = nullptr;
	const UEdGraphPin* UsePin = FBlueprintEditorUtils::FindFirstCompilerRelevantLinkedPin(LinkedPin);
	if (!UsePin)
	{
		return;
	}

	if (const UK2Node_CustomEvent* CreateCustomEvent = Cast<UK2Node_CustomEvent>(UsePin->GetOwningNode()))
	{
		FoundFunction = CreateCustomEvent->EventReference.ResolveMember<UFunction>();
	}
	else if (const UK2Node_CreateDelegate* CreateDelegateNode = Cast<UK2Node_CreateDelegate>(UsePin->GetOwningNode()))
	{
		FMemberReference MemberReference;
		MemberReference.SetDirect(CreateDelegateNode->SelectedFunctionName, CreateDelegateNode->SelectedFunctionGuid, CreateDelegateNode->GetScopeClass(), false);
		FoundFunction = MemberReference.ResolveMember<UFunction>();
	}

	if (IsValid(FoundFunction))
	{
		UK2Node_CallFunction* DelegateFunctionNode = CompilerContext.SpawnIntermediateNode<UK2Node_CallFunction>(this, SourceGraph);
		DelegateFunctionNode->SetFromFunction(FoundFunction);
		DelegateFunctionNode->AllocateDefaultPins();

		TArray<UEdGraphPin*> DataTypePins = GetAllDataTypePins();
		for (int32 i = 0; i < DataTypePins.Num(); ++i)
		{
			const UEdGraphPin* DataTypePin = DataTypePins[i];
			if (const UFunction* ConvertFunction = UGameEventNodeUtils::GetConvertFunction(DataTypePin))
			{
				UK2Node_CallFunction* ConvertFunctionNode = CompilerContext.SpawnIntermediateNode<UK2Node_CallFunction>(this, SourceGraph);
				ConvertFunctionNode->SetFromFunction(ConvertFunction);
				ConvertFunctionNode->AllocateDefaultPins();

				UEdGraphPin* WrapperEventPropertyPin = WrapperEventNode->FindPinChecked(TEXT("Property"));

				if (WrapperEventPropertyPin->PinType.ContainerType == EPinContainerType::Array)
				{
					UK2Node_CallArrayFunction* ArrayGetNode = CompilerContext.SpawnIntermediateNode<UK2Node_CallArrayFunction>(this, SourceGraph);

					ArrayGetNode->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UKismetArrayLibrary, Array_Get)));
					ArrayGetNode->AllocateDefaultPins();

					UEdGraphPin* ArrayPin = ArrayGetNode->FindPinChecked(TEXT("TargetArray"));
					WrapperEventPropertyPin->MakeLinkTo(ArrayPin);
					ArrayPin->PinType = WrapperEventPropertyPin->PinType;

					UEdGraphPin* ArrayIndexPin = ArrayGetNode->FindPinChecked(TEXT("Index"));
					ArrayIndexPin->DefaultValue = FString::Printf(TEXT("%d"), i);

					UEdGraphPin* ArrayItemPin = ArrayGetNode->FindPinChecked(TEXT("Item"));
					ArrayItemPin->PinType = WrapperEventPropertyPin->PinType;
					ArrayItemPin->PinType.ContainerType = EPinContainerType::None;

					UEdGraphPin* ConvertFunctionInPropPin = ConvertFunctionNode->FindPinChecked(TEXT("InProp"));
					ArrayItemPin->MakeLinkTo(ConvertFunctionInPropPin);

					const FString ParamName = i == 0 ? TEXT("Value") : FString::Printf(TEXT("Value%d"), i);
					if (UEdGraphPin* DelegateFunctionValuePin = DelegateFunctionNode->FindPin(ParamName))
					{
						UEdGraphPin* ConvertFunctionOutValuePin = ConvertFunctionNode->FindPinChecked(TEXT("OutValue"));
						ConvertFunctionOutValuePin->PinType = DelegateFunctionValuePin->PinType;
						ConvertFunctionOutValuePin->MakeLinkTo(DelegateFunctionValuePin);
					}
				}
			}
		}

		UEdGraphPin* WrapperEventThenPin = WrapperEventNode->GetThenPin();
		UEdGraphPin* DelegateFunctionExecPin = DelegateFunctionNode->GetExecPin();
		if (WrapperEventThenPin && DelegateFunctionExecPin)
		{
			WrapperEventThenPin->MakeLinkTo(DelegateFunctionExecPin);
		}
	}
	else
	{
		CompilerContext.MessageLog.Warning(*NSLOCTEXT("GameEventNode", "AddListener_DelegateInvalid", "Delegate node is invalid, please recreate! @@").ToString(), this);
	}
}

void UK2Node_AddListener::AddDataTypePinAtIndex(const int32 Index)
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	const int32 CurrentCount = GetDataTypePinCount();
	const int32 TargetIndex = Index < 0 ? CurrentCount : FMath::Clamp(Index, 0, CurrentCount);

	const FName PinName = UGameEventNodeUtils::GetMultiParameterPinName(FK2Node_AddListenerPinName::DataTypePinName, TargetIndex);
	UEdGraphPin* DataTypePin = CreatePin(EGPD_Input, UEdGraphSchema_K2::PC_Boolean, PinName);
	DataTypePin->bNotConnectable = true;

	UpdateEventSignature();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
}

void UK2Node_AddListener::RemoveDataTypePinAtIndex(const int32 Index)
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()
	TArray<UEdGraphPin*> DataTypePins = GetAllDataTypePins();
	if (DataTypePins.Num() > 0 && Index < DataTypePins.Num())
	{
		UEdGraphPin* LastPin = (Index < 0) ? DataTypePins.Last() : DataTypePins[Index];
		Pins.Remove(LastPin);
		DestroyPin(LastPin);
	}

	UpdateEventSignature();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
}

TArray<UEdGraphPin*> UK2Node_AddListener::GetAllDataTypePins() const
{
	TArray<UEdGraphPin*> DataTypePins;
	for (int32 i = 0; i < GlobalConfig.MaxParameterNum; ++i)
	{
		const FName PinName = UGameEventNodeUtils::GetMultiParameterPinName(FK2Node_AddListenerPinName::DataTypePinName, i);
		if (UEdGraphPin* Pin = FindPin(PinName))
		{
			DataTypePins.Add(Pin);
		}
		else
		{
			break;
		}
	}
	return DataTypePins;
}

UEdGraphPin* UK2Node_AddListener::GetDataTypePinByIndex(const int32 Index) const
{
	const FName PinName = UGameEventNodeUtils::GetMultiParameterPinName(FK2Node_AddListenerPinName::DataTypePinName, Index);
	return FindPin(PinName);
}

int32 UK2Node_AddListener::GetDataTypePinCount() const
{
	return GetAllDataTypePins().Num();
}

#pragma region PinAccessors

UEdGraphPin* UK2Node_AddListener::GetDataTypePin() const
{
	return FindPin(FK2Node_AddListenerPinName::DataTypePinName);
}

UEdGraphPin* UK2Node_AddListener::GetSelfPin() const
{
	UEdGraphPin* Pin = FindPin(UEdGraphSchema_K2::PN_Self);
	check(Pin == nullptr || Pin->Direction == EGPD_Input);
	return Pin;
}

UEdGraphPin* UK2Node_AddListener::GetFunctionNamePin() const
{
	UEdGraphPin* Pin = FindPin(FK2Node_AddListenerPinName::FunctionNamePinName);
	check(Pin == nullptr || Pin->Direction == EGPD_Input);
	return Pin;
}

UEdGraphPin* UK2Node_AddListener::GetBindTypePin() const
{
	UEdGraphPin* Pin = FindPin(FK2Node_AddListenerPinName::EventBindTypePinName);
	check(Pin == nullptr || Pin->Direction == EGPD_Input);
	return Pin;
}

UEdGraphPin* UK2Node_AddListener::GetDelegatePin() const
{
	UEdGraphPin* Pin = FindPin(FK2Node_AddListenerPinName::DelegatePinName);
	check(Pin == nullptr || Pin->Direction == EGPD_Input);
	return Pin;
}

#pragma endregion

#undef LOCTEXT_NAMESPACE
