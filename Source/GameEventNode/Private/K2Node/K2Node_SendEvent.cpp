#include "K2Node/K2Node_SendEvent.h"

#include "GameEventBlueprintLibrary.h"
#include "GameEventNodeLog.h"
#include "KismetCompiler.h"
#include "GameEventNodeTypes.h"
#include "GameEventNodeUtils.h"
#include "GameEventTypeManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/Engine.h"
#include "Editor.h"
#include "TimerManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_EnumLiteral.h"

#define LOCTEXT_NAMESPACE "UK2Node_SendEvent"

struct FK2Node_SendEventPinName
{
	static const FName PinnedName;
	static const FName ParamDataName;
};

const FName FK2Node_SendEventPinName::PinnedName(TEXT("Pinned"));
const FName FK2Node_SendEventPinName::ParamDataName(TEXT("ParamData"));

void UK2Node_SendEvent::AllocateDefaultPins()
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	Super::AllocateDefaultPins();

	CreatePin(EGPD_Input, UEdGraphSchema_K2::PC_Exec, UEdGraphSchema_K2::PN_Execute);
	CreatePin(EGPD_Output, UEdGraphSchema_K2::PC_Exec, UEdGraphSchema_K2::PN_Then);

	UEdGraphPin* SelfPin = CreatePin(EGPD_Input, UEdGraphSchema_K2::PC_Object, UObject::StaticClass(), UEdGraphSchema_K2::PN_Self);
	SelfPin->PinFriendlyName = NSLOCTEXT("GameEventNode", "Target", "Target");
	SelfPin->PinToolTip = NSLOCTEXT("GameEventNode", "Target_Tooltip", "Target object for listening").ToString();

	CreatePin(EGPD_Input, UEdGraphSchema_K2::PC_Boolean, FK2Node_SendEventPinName::PinnedName);

	CreateEventIdentifierPins(1);
}

FText UK2Node_SendEvent::GetTooltipText() const
{
	return FText::Format(NSLOCTEXT("GameEventNode", "SendEvent_Tooltip", "Sends an event to the game event system. 【{0}】"), FText::FromName(GetFName()));
}

FText UK2Node_SendEvent::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	return NSLOCTEXT("GameEventNode", "SendEvent_Title", "Send Event");
}

FText UK2Node_SendEvent::GetKeywords() const
{
	return FText::Format(NSLOCTEXT("GameEventNode", "SendEvent_Keywords", "{0} send event sendevent trigger fire emit dispatch broadcast"), Super::GetKeywords());
}

void UK2Node_SendEvent::PostReconstructNode()
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	Super::PostReconstructNode();

	RefreshPinTypes();
	UpdateEventTypeNotificationBinding();

	const FString PrefixStr = FK2Node_SendEventPinName::ParamDataName.ToString();

	for (int32 Index = Pins.Num() - 1; Index >= 0; --Index)
	{
		if (const UEdGraphPin* Pin = Pins[Index])
		{
			if (!Pin->GetOwningNodeUnchecked())
			{
				Pins.RemoveAt(Index);
				continue;
			}
			const FString PinNameStr = Pin->PinName.ToString();
			if (PinNameStr.StartsWith(PrefixStr) && PinNameStr.Len() > PrefixStr.Len())
			{
				const FString NumberPart = PinNameStr.Mid(PrefixStr.Len());
				int32 IndexNumber = 0;
				if (LexTryParseString<int32>(IndexNumber, *NumberPart) && IndexNumber >= GlobalConfig.MaxParameterNum)
				{
					Pins.RemoveAt(Index);
				}
			}
		}
	}
}

void UK2Node_SendEvent::PinDefaultValueChanged(UEdGraphPin* Pin)
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	Super::PinDefaultValueChanged(Pin);

	if (Pin && (Pin->PinName == FGameEventBasePinNames::EventIdTypePinName ||
	            Pin->PinName == FGameEventBasePinNames::EventTagPinName ||
	            Pin->PinName == FGameEventBasePinNames::EventStringPinName))
	{
		UpdateEventTypeNotificationBinding();
		RefreshPinTypes();
	}
}

void UK2Node_SendEvent::ReallocatePinsDuringReconstruction(TArray<UEdGraphPin*>& OldPins)
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	AllocateDefaultPins();

	for (const UEdGraphPin* OldPin : OldPins)
	{
		if (!OldPin)
		{
			continue;
		}

		bool bIsParamDataPin = false;
		if (OldPin->PinName == FK2Node_SendEventPinName::ParamDataName)
		{
			bIsParamDataPin = true;
		}
		else
		{
			const FString PinNameStr = OldPin->PinName.ToString();
			const FString PrefixStr = FK2Node_SendEventPinName::ParamDataName.ToString();
			if (PinNameStr.StartsWith(PrefixStr) && PinNameStr.Len() > PrefixStr.Len())
			{
				const FString NumberPart = PinNameStr.Mid(PrefixStr.Len());
				if (NumberPart.IsNumeric())
				{
					bIsParamDataPin = true;
				}
			}
		}

		if (bIsParamDataPin)
		{
			UEdGraphPin* NewPin = FindPin(OldPin->PinName);
			if (!NewPin)
			{
				NewPin = CreatePin(EGPD_Input, OldPin->PinType.PinCategory, OldPin->PinName);
			}
			NewPin->PinType = OldPin->PinType;
			NewPin->DefaultObject = OldPin->DefaultObject;
			NewPin->DefaultTextValue = OldPin->DefaultTextValue;
			NewPin->DefaultValue = OldPin->DefaultValue;
			NewPin->bDefaultValueIsIgnored =
				NewPin->PinType.PinCategory == UEdGraphSchema_K2::PC_Object ||
				NewPin->PinType.PinCategory == UEdGraphSchema_K2::PC_Class ||
				NewPin->PinType.PinCategory == UEdGraphSchema_K2::PC_SoftObject ||
				NewPin->PinType.PinCategory == UEdGraphSchema_K2::PC_SoftClass;
		}
	}

	RestoreSplitPins(OldPins);
}

void UK2Node_SendEvent::ExpandNode(FKismetCompilerContext& CompilerContext, UEdGraph* SourceGraph)
{
	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME()

	Super::ExpandNode(CompilerContext, SourceGraph);

	static TMap<FName, FName> MakeLiteralFunctionTable =
	{
		{ UEdGraphSchema_K2::PC_Boolean, TEXT("MakeLiteralBool") },
		{ UEdGraphSchema_K2::PC_Byte, TEXT("MakeLiteralByte") },
		{ UEdGraphSchema_K2::PC_Int, TEXT("MakeLiteralInt") },
		{ UEdGraphSchema_K2::PC_Int64, TEXT("MakeLiteralInt64") },
		{ UEdGraphSchema_K2::PC_Name, TEXT("MakeLiteralName") },
		{ UEdGraphSchema_K2::PC_Real, TEXT("MakeLiteralDouble") },
		{ UEdGraphSchema_K2::PC_String, TEXT("MakeLiteralString") },
		{ UEdGraphSchema_K2::PC_Text, TEXT("MakeLiteralText") },
	};

	static const FName WorldContextObjectParamName(TEXT("WorldContextObject"));
	static const FName EventNameParamName(TEXT("EventName"));
	static const FName PinnedParamName(TEXT("bPinned"));

	UEdGraphPin* ExecPin = GetExecPin();
	UEdGraphPin* ThenPin = GetThenPin();
	UEdGraphPin* SelfPin = GetSelfPin();
	UEdGraphPin* PinnedPin = GetPinnedPin();

	if (!ExecPin || !ThenPin || !SelfPin || !PinnedPin)
	{
		CompilerContext.MessageLog.Error(*NSLOCTEXT("GameEventNode", "InvalidPins", "Invalid pins in @@").ToString(), this);
		return;
	}

	// 若多个监听蓝图对同一事件声明了互相矛盾的参数签名，禁止 SendEvent 静默择一编译，直接报编译错误并列出所有冲突蓝图
	{
		const FString CurrentEventName = GetCurrentEventName();
		TArray<FEventSignatureConflict> ConflictingSources;
		if (!CurrentEventName.IsEmpty() && FGameEventTypeManager::Get()->HasAnyEventSignatureConflict(CurrentEventName, ConflictingSources))
		{
			TArray<FString> SourceDetails;
			SourceDetails.Reserve(ConflictingSources.Num());
			for (const FEventSignatureConflict& Source : ConflictingSources)
			{
				SourceDetails.Add(FString::Printf(TEXT("%s (%s)"), *Source.SourcePath, *Source.TypeInfo.ToString()));
			}
			const FString ConflictErrorText = FString::Printf(
				TEXT("GameEvent[%s] has conflicting listener signatures across Blueprints: %s. Please unify listener signatures before compiling SendEvent! @@"),
				*CurrentEventName, *FString::Join(SourceDetails, TEXT(", ")));
			CompilerContext.MessageLog.Error(*ConflictErrorText, this);
			BreakAllNodeLinks();
			return;
		}
	}

	if (!CheckParamDataPinsTypeMatch())
	{
		CompilerContext.MessageLog.Error(*NSLOCTEXT("GameEventNode", "ParamDataMatch", "Type mismatch, please refresh the node! @@").ToString(), this);
		return;
	}

	const TArray<UEdGraphPin*> ParamDataPins = GetAllParamDataPins();
	const int32 ParamCount = ParamDataPins.Num();
	for (const UEdGraphPin* ParamDataPin : ParamDataPins)
	{
		if (!ParamDataPin)
		{
			CompilerContext.MessageLog.Error(*NSLOCTEXT("GameEventNode", "InvalidParamPin", "Invalid parameter pin in @@").ToString(), this);
			return;
		}

		const bool bHasConnection = ParamDataPin->LinkedTo.Num() > 0;
		const bool bHasDefaultValue = !ParamDataPin->DefaultValue.IsEmpty() || ParamDataPin->DefaultObject != nullptr || !ParamDataPin->DefaultTextValue.IsEmpty();

		if (!bHasConnection && !bHasDefaultValue)
		{
			// Booleans, strings, and texts can legitimately have an empty default string.
			const FName Category = ParamDataPin->PinType.PinCategory;
			if (Category != UEdGraphSchema_K2::PC_Boolean &&
			    Category != UEdGraphSchema_K2::PC_String &&
			    Category != UEdGraphSchema_K2::PC_Text)
			{
				const FText MessageLog = FText::Format(NSLOCTEXT("GameEventNode", "ParamDataValid", "Parameter '{0}' is not connected and has no default value! @@"), FText::FromString(ParamDataPin->PinName.ToString()));
				CompilerContext.MessageLog.Error(*MessageLog.ToString(), this);
				return;
			}
		}
	}

	FName CallFuncName;
	UK2Node_CallFunction* CallFuncNode = CompilerContext.SpawnIntermediateNode<UK2Node_CallFunction>(this, SourceGraph);

	const bool bHasParam = ParamCount > 0;
	if (bHasParam)
	{
		CallFuncName = FName(*FString::Format(TEXT("SendEventParam{0}"), { ParamCount }));
		if (UGameEventBlueprintLibrary::StaticClass()->FindFunctionByName(CallFuncName) == nullptr)
		{
			const FText MessageLog = FText::Format(NSLOCTEXT("GameEventNode", "CallFuncValid", "Function Name '{0}' Invalid! @@"), FText::FromString(CallFuncName.ToString()));
			CompilerContext.MessageLog.Error(*MessageLog.ToString(), this);
			return;
		}
	}
	else
	{
		CallFuncName = GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, SendEvent_NoParam);
	}

	if (!CallFuncName.IsNone())
	{
		CallFuncNode->FunctionReference.SetExternalMember(CallFuncName, UGameEventBlueprintLibrary::StaticClass());
		CallFuncNode->AllocateDefaultPins();

		UEdGraphPin* WorldContextObjectParam = CallFuncNode->FindPinChecked(WorldContextObjectParamName);
		UEdGraphPin* EventNameParam = CallFuncNode->FindPinChecked(EventNameParamName);
		UEdGraphPin* PinnedParam = CallFuncNode->FindPinChecked(PinnedParamName);

		ConnectEventNameWithTagConversion(CompilerContext, SourceGraph, EventNameParam);

		CompilerContext.MovePinLinksToIntermediate(*SelfPin, *WorldContextObjectParam);
		CompilerContext.MovePinLinksToIntermediate(*PinnedPin, *PinnedParam);

		if (bHasParam)
		{
			for (int32 i = 0; i < ParamCount; ++i)
			{
				if (UEdGraphPin* ParamDataPin = ParamDataPins[i])
				{
					const FName ParamDataParamName = i == 0 ? FName(TEXT("ParamData")) : FName(*FString::Printf(TEXT("ParamData%d"), i));
					UEdGraphPin* ParamDataParam = CallFuncNode->FindPinChecked(ParamDataParamName);
					ParamDataParam->PinType = ParamDataPin->PinType;

					// Unconnected literal pins need a MakeLiteral node so CustomThunk can read valid property addresses.
					if (ParamDataPin->LinkedTo.Num() == 0)
					{
						if (const FName* MakeLiteralFunctionName = MakeLiteralFunctionTable.Find(ParamDataPin->PinType.PinCategory))
						{
							if (ParamDataPin->PinType.PinCategory == UEdGraphSchema_K2::PC_Byte && ParamDataPin->PinType.PinSubCategoryObject.Get())
							{
								UK2Node_EnumLiteral* EnumLiteralNode = CompilerContext.SpawnIntermediateNode<UK2Node_EnumLiteral>(this, SourceGraph);
								EnumLiteralNode->Enum = CastChecked<UEnum>(ParamDataPin->PinType.PinSubCategoryObject.Get());
								EnumLiteralNode->AllocateDefaultPins();

								UEdGraphPin* EnumInputPin = EnumLiteralNode->FindPinChecked(UK2Node_EnumLiteral::GetEnumInputPinName());
								CompilerContext.MovePinLinksToIntermediate(*ParamDataPin, *EnumInputPin);

								UEdGraphPin* EnumOutputPin = EnumLiteralNode->FindPinChecked(UEdGraphSchema_K2::PN_ReturnValue);
								ParamDataParam->MakeLinkTo(EnumOutputPin);
							}
							else
							{
								const UFunction* MakeLiteralFunction = UKismetSystemLibrary::StaticClass()->FindFunctionByName(*MakeLiteralFunctionName);
								UK2Node_CallFunction* MakeLiteralNode = CompilerContext.SpawnIntermediateNode<UK2Node_CallFunction>(this, SourceGraph);
								MakeLiteralNode->SetFromFunction(MakeLiteralFunction);
								MakeLiteralNode->AllocateDefaultPins();

								UEdGraphPin* MakeLiteralValuePin = MakeLiteralNode->FindPinChecked(TEXT("Value"));
								CompilerContext.MovePinLinksToIntermediate(*ParamDataPin, *MakeLiteralValuePin);
								UEdGraphPin* OutputPin = MakeLiteralNode->GetReturnValuePin();
								ParamDataParam->MakeLinkTo(OutputPin);
							}
						}
						else
						{
							CompilerContext.MovePinLinksToIntermediate(*ParamDataPin, *ParamDataParam);
						}
					}
					else
					{
						CompilerContext.MovePinLinksToIntermediate(*ParamDataPin, *ParamDataParam);
					}
				}
			}
		}

		CompilerContext.MovePinLinksToIntermediate(*ExecPin, *CallFuncNode->GetExecPin());
		CompilerContext.MovePinLinksToIntermediate(*ThenPin, *CallFuncNode->GetThenPin());
	}

	BreakAllNodeLinks();
}

void UK2Node_SendEvent::DestroyNode()
{
	UnbindEventTypeNotification();
	Super::DestroyNode();
}

void UK2Node_SendEvent::BeginDestroy()
{
	UnbindEventTypeNotification();
	Super::BeginDestroy();
}

void UK2Node_SendEvent::UpdateEventTypeNotificationBinding()
{
	if (!GIsEditor || IsTemplate() || HasAnyFlags(RF_ClassDefaultObject))
	{
		return;
	}

	const FString CurrentEventName = GetCurrentEventName();
	if (CurrentEventName == BoundEventName)
	{
		return;
	}

	UnbindEventTypeNotification();

	if (!CurrentEventName.IsEmpty())
	{
		TWeakObjectPtr<UK2Node_SendEvent> WeakThis(this);
		const bool bBound = FGameEventTypeManager::Get()->BindEventTypeNotify(
			CurrentEventName,
			GetUniqueID(),
			[WeakThis]()
			{
				if (UK2Node_SendEvent* Self = WeakThis.Get(); Self && IsValid(Self))
				{
					Self->RefreshPinTypes();
				}
			});

		if (bBound)
		{
			BoundEventName = CurrentEventName;
		}
		UE_LOG_GAS_EDITOR(TEXT("Bind Event Type Change Notify %s! Node '%d' for event '%s' (%s)"), bBound ? TEXT("Success") : TEXT("Failure"), GetUniqueID(), *CurrentEventName, *GetFullName());
	}
}

void UK2Node_SendEvent::UnbindEventTypeNotification()
{
	if (!BoundEventName.IsEmpty())
	{
		if (FGameEventTypeManager* Manager = FGameEventTypeManager::TryGet())
		{
			const bool bUnbound = Manager->UnBindEventTypeNotify(BoundEventName, GetUniqueID());
			UE_LOG_GAS_EDITOR(TEXT("UnBind Event Type Change Notify %s! Node '%d' for event '%s'"), bUnbound ? TEXT("Success") : TEXT("Failure"), GetUniqueID(), *BoundEventName);
		}
		BoundEventName.Empty();
	}
}

void UK2Node_SendEvent::RefreshPinTypes()
{
	if (!GIsEditor || IsTemplate() || HasAnyFlags(RF_ClassDefaultObject))
	{
		return;
	}

	// 资产加载期间直接修改 Pin 可能干扰反序列化，延后到下一帧待包加载完毕后同步最新跨蓝图签名
	if (UE::GetIsEditorLoadingPackage())
	{
		if (GEditor && !IsRunningCommandlet() && !bPendingDeferredRefresh)
		{
			bPendingDeferredRefresh = true;
			TWeakObjectPtr<UK2Node_SendEvent> WeakThis(this);
			GEditor->GetTimerManager()->SetTimerForNextTick([WeakThis]()
			{
				if (UK2Node_SendEvent* Self = WeakThis.Get(); Self && IsValid(Self))
				{
					Self->bPendingDeferredRefresh = false;
					Self->RefreshPinTypes();
				}
			});
		}
		return;
	}

	GAME_SCOPED_TRACK_LOG_AUTO_BLUEPRINT_NAME();

	const FString EventName = GetCurrentEventName();
	const TArray<UEdGraphPin*> CurrentParamDataPins = GetAllParamDataPins();

	if (EventName.IsEmpty())
	{
		for (UEdGraphPin* ParamDataPin : CurrentParamDataPins)
		{
			if (ParamDataPin)
			{
				SafeRemovePin(ParamDataPin);
			}
		}
		if (UEdGraph* Graph = GetGraph())
		{
			Graph->NotifyNodeChanged(this);
		}
		return;
	}

	FEventTypeInfo TypeInfo;
	const bool bHasTypeInfo = FGameEventTypeManager::Get()->GetEventTypeInfo(EventName, TypeInfo);

	// Anti-disconnect safeguard: if no signature is registered yet (e.g. C++-only event or AssetRegistry still scanning),
	// preserve existing pins and links instead of destroying user connections.
	if (!bHasTypeInfo)
	{
		return;
	}

	const int32 ExpectedParamCount = TypeInfo.GetParameterCount();

	if (ExpectedParamCount == 0)
	{
		for (UEdGraphPin* ParamDataPin : CurrentParamDataPins)
		{
			if (ParamDataPin)
			{
				SafeRemovePin(ParamDataPin);
			}
		}
	}
	else
	{
		const int32 CurrentParamCount = CurrentParamDataPins.Num();

		if (CurrentParamCount > ExpectedParamCount)
		{
			for (int32 i = CurrentParamCount - 1; i >= ExpectedParamCount; --i)
			{
				if (UEdGraphPin* PinToRemove = CurrentParamDataPins[i])
				{
					SafeRemovePin(PinToRemove);
				}
			}
		}

		for (int32 i = 0; i < ExpectedParamCount; ++i)
		{
			const FEventParameterInfo* ParamInfo = TypeInfo.GetParameterInfo(i);
			if (!ParamInfo)
			{
				continue;
			}

			UEdGraphPin* CurrentPin = i < CurrentParamDataPins.Num() ? CurrentParamDataPins[i] : nullptr;

			UObject* CurrentSubObj = CurrentPin ? UGameEventNodeUtils::CanonicalizeSubCategoryObject(CurrentPin->PinType.PinSubCategoryObject.Get()) : nullptr;
			UObject* ExpectedSubObj = UGameEventNodeUtils::CanonicalizeSubCategoryObject(ParamInfo->PinSubCategoryObject.Get());

			bool bIsCompatible = CurrentPin &&
			                     CurrentPin->PinType.PinCategory == ParamInfo->PinCategory &&
			                     CurrentPin->PinType.PinSubCategory == ParamInfo->PinSubCategory &&
			                     CurrentSubObj == ExpectedSubObj &&
			                     CurrentPin->PinType.ContainerType == ParamInfo->ContainerType;

			if (bIsCompatible && ParamInfo->IsMap())
			{
				UObject* CurrentValObj = UGameEventNodeUtils::CanonicalizeSubCategoryObject(CurrentPin->PinType.PinValueType.TerminalSubCategoryObject.Get());
				UObject* ExpectedValObj = UGameEventNodeUtils::CanonicalizeSubCategoryObject(ParamInfo->PinValueType.TerminalSubCategoryObject.Get());
				bIsCompatible =
					CurrentPin->PinType.PinValueType.TerminalCategory == ParamInfo->PinValueType.TerminalCategory &&
					CurrentPin->PinType.PinValueType.TerminalSubCategory == ParamInfo->PinValueType.TerminalSubCategory &&
					CurrentValObj == ExpectedValObj;
			}

			if (bIsCompatible)
			{
				continue;
			}

			// 记录原槽位或前一个 ParamData 引脚的下一个位置，避免修改靠前参数类型时打乱 Pins 视觉顺序
			int32 InsertPinIndex = INDEX_NONE;
			if (CurrentPin)
			{
				InsertPinIndex = Pins.IndexOfByKey(CurrentPin);
				SafeRemovePin(CurrentPin);
			}
			else if (i > 0)
			{
				if (const UEdGraphPin* PrevPin = GetParamDataPinByIndex(i - 1))
				{
					const int32 PrevIndex = Pins.IndexOfByKey(PrevPin);
					if (PrevIndex != INDEX_NONE)
					{
						InsertPinIndex = PrevIndex + 1;
					}
				}
			}

			if (UEdGraphPin* NewParamDataPin = CreateParamDataPinAtIndex(i, ParamInfo->PinCategory, InsertPinIndex))
			{
				NewParamDataPin->PinType.PinCategory = ParamInfo->PinCategory;
				NewParamDataPin->PinType.PinSubCategory = ParamInfo->PinSubCategory;
				NewParamDataPin->PinType.PinSubCategoryObject = ExpectedSubObj;
				NewParamDataPin->PinType.PinValueType = ParamInfo->PinValueType;
				if (ParamInfo->IsMap())
				{
					NewParamDataPin->PinType.PinValueType.TerminalSubCategoryObject =
						UGameEventNodeUtils::CanonicalizeSubCategoryObject(ParamInfo->PinValueType.TerminalSubCategoryObject.Get());
				}
				NewParamDataPin->PinType.ContainerType = ParamInfo->ContainerType;

				if (NewParamDataPin->PinType.PinCategory == UEdGraphSchema_K2::PC_Object ||
				    NewParamDataPin->PinType.PinCategory == UEdGraphSchema_K2::PC_Class ||
				    NewParamDataPin->PinType.PinCategory == UEdGraphSchema_K2::PC_SoftObject ||
				    NewParamDataPin->PinType.PinCategory == UEdGraphSchema_K2::PC_SoftClass)
				{
					NewParamDataPin->bDefaultValueIsIgnored = true;
				}
				else
				{
					NewParamDataPin->bDefaultValueIsIgnored = false;
				}

				GetDefault<UEdGraphSchema_K2>()->SetPinAutogeneratedDefaultValueBasedOnType(NewParamDataPin);
			}
		}
	}

	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
}

void UK2Node_SendEvent::SafeRemovePin(UEdGraphPin* PinToRemove)
{
	if (!PinToRemove)
	{
		return;
	}

	if (PinToRemove->SubPins.Num() > 0)
	{
		if (const UEdGraphSchema_K2* K2Schema = GetDefault<UEdGraphSchema_K2>())
		{
			K2Schema->RecombinePin(PinToRemove);
		}
	}

	PinToRemove->BreakAllPinLinks(true);
	RemovePin(PinToRemove);
}

UEdGraphPin* UK2Node_SendEvent::CreateParamDataPinAtIndex(const int32 Index, const FName PinCategory, const int32 InsertPinIndex)
{
	const FName PinName = UGameEventNodeUtils::GetMultiParameterPinName(FK2Node_SendEventPinName::ParamDataName, Index);
	FCreatePinParams PinParams;
	if (InsertPinIndex != INDEX_NONE)
	{
		PinParams.Index = FMath::Clamp(InsertPinIndex, 0, Pins.Num());
	}
	UEdGraphPin* Pin = CreatePin(EGPD_Input, PinCategory, PinName, PinParams);
	if (Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Object)
	{
		Pin->bDefaultValueIsIgnored = true;
	}
	else
	{
		Pin->bDefaultValueIsIgnored = false;
	}

	return Pin;
}

TArray<UEdGraphPin*> UK2Node_SendEvent::GetAllParamDataPins() const
{
	TArray<UEdGraphPin*> ParamDataPins;

	int32 Index = 0;
	while (UEdGraphPin* Pin = GetParamDataPinByIndex(Index))
	{
		ParamDataPins.Add(Pin);
		Index++;
	}
	return ParamDataPins;
}

UEdGraphPin* UK2Node_SendEvent::GetParamDataPinByIndex(const int32 Index) const
{
	const FName PinName = UGameEventNodeUtils::GetMultiParameterPinName(FK2Node_SendEventPinName::ParamDataName, Index);
	return FindPin(PinName);
}

bool UK2Node_SendEvent::CheckParamDataPinsTypeMatch() const
{
	const FString EventName = GetCurrentEventName();
	FEventTypeInfo TypeInfo;
	if (EventName.IsEmpty() || !FGameEventTypeManager::Get()->GetEventTypeInfo(EventName, TypeInfo))
	{
		return true;
	}

	const TArray<UEdGraphPin*> ParamDataPins = GetAllParamDataPins();
	const int32 ExpectedParamCount = TypeInfo.GetParameterCount();

	if (ParamDataPins.Num() != ExpectedParamCount)
	{
		return false;
	}

	for (int32 i = 0; i < ParamDataPins.Num(); ++i)
	{
		const UEdGraphPin* ParamDataPin = ParamDataPins[i];
		const FEventParameterInfo* ExpectedParam = TypeInfo.GetParameterInfo(i);

		if (!ParamDataPin || !ExpectedParam)
		{
			return false;
		}

		const FEdGraphPinType& PinType = ParamDataPin->PinType;

		UObject* PinSubObj = UGameEventNodeUtils::CanonicalizeSubCategoryObject(PinType.PinSubCategoryObject.Get());
		UObject* ExpectedSubObj = UGameEventNodeUtils::CanonicalizeSubCategoryObject(ExpectedParam->PinSubCategoryObject.Get());

		if (PinType.PinCategory != ExpectedParam->PinCategory ||
		    PinType.PinSubCategory != ExpectedParam->PinSubCategory ||
		    PinSubObj != ExpectedSubObj)
		{
			return false;
		}

		if (PinType.ContainerType != ExpectedParam->ContainerType)
		{
			return false;
		}

		if (ExpectedParam->IsMap())
		{
			UObject* PinValObj = UGameEventNodeUtils::CanonicalizeSubCategoryObject(PinType.PinValueType.TerminalSubCategoryObject.Get());
			UObject* ExpectedValObj = UGameEventNodeUtils::CanonicalizeSubCategoryObject(ExpectedParam->PinValueType.TerminalSubCategoryObject.Get());
			if (PinType.PinValueType.TerminalCategory != ExpectedParam->PinValueType.TerminalCategory ||
			    PinType.PinValueType.TerminalSubCategory != ExpectedParam->PinValueType.TerminalSubCategory ||
			    PinValObj != ExpectedValObj)
			{
				return false;
			}
		}
	}

	return true;
}

#pragma region "GetPin"
UEdGraphPin* UK2Node_SendEvent::GetSelfPin() const
{
	UEdGraphPin* Pin = FindPin(UEdGraphSchema_K2::PN_Self);
	check(Pin == nullptr || Pin->Direction == EGPD_Input);
	return Pin;
}

UEdGraphPin* UK2Node_SendEvent::GetPinnedPin() const
{
	UEdGraphPin* Pin = FindPin(FK2Node_SendEventPinName::PinnedName);
	check(Pin == nullptr || Pin->Direction == EGPD_Input);
	return Pin;
}

UEdGraphPin* UK2Node_SendEvent::GetParamDataPin() const
{
	UEdGraphPin* Pin = FindPin(FK2Node_SendEventPinName::ParamDataName);
	check(Pin == nullptr || Pin->Direction == EGPD_Input);
	return Pin;
}
#pragma endregion

#undef LOCTEXT_NAMESPACE
