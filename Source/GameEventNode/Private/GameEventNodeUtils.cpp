#include "GameEventNodeUtils.h"
#include "GameEventBlueprintLibrary.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "GameplayTagContainer.h"

bool UGameEventNodeUtils::IsDelegateMode(const UEdGraphPin* Pin)
{
	if (!Pin)
	{
		return false;
	}

	static const UEnum* EventBindTypeEnum = StaticEnum<EEventBindType>();
	const FString BindTypeValue = Pin->GetDefaultAsString();
	const int32 BindTypeEnumIndex = EventBindTypeEnum->GetIndexByNameString(BindTypeValue);
	return BindTypeEnumIndex != INDEX_NONE && EventBindTypeEnum->GetValueByIndex(BindTypeEnumIndex) == static_cast<int64>(EEventBindType::Delegate);
}

bool UGameEventNodeUtils::IsStringEventId(const UEdGraphPin* Pin)
{
	if (!Pin)
	{
		return false;
	}
	static const UEnum* EventIdTypeEnum = StaticEnum<EEventIdType>();
	const FString EventIdTypeValue = Pin->GetDefaultAsString();
	const int32 EventIdTypeIndex = EventIdTypeEnum->GetIndexByNameString(EventIdTypeValue);
	return EventIdTypeIndex != INDEX_NONE && EventIdTypeEnum->GetValueByIndex(EventIdTypeIndex) == static_cast<int64>(EEventIdType::StringBased);
}

void UGameEventNodeUtils::ClearPinValue(UEdGraphPin* Pin)
{
	if (Pin)
	{
		Pin->DefaultValue = TEXT("");
		Pin->DefaultObject = nullptr;
		Pin->DefaultTextValue = FText::GetEmpty();
		Pin->bHidden = true;
		if (Pin->LinkedTo.Num() > 0)
		{
			Pin->BreakAllPinLinks();
		}
	}
}

FString UGameEventNodeUtils::GetEventName(const UEdGraphPin* Pin)
{
	if (!Pin)
	{
		return FString();
	}

	if (Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_String)
	{
		return Pin->GetDefaultAsString();
	}
	if (Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Struct && Pin->PinType.PinSubCategoryObject == TBaseStructure<FGameplayTag>::Get())
	{
		FString TagValue = Pin->GetDefaultAsString();

		if (TagValue.IsEmpty() || TagValue == TEXT("None") || TagValue == TEXT("(TagName=\"\")"))
		{
			return FString();
		}

		// The format is usually : (TagName="YourTag.Name")
		const int32 StartQuote = TagValue.Find(TEXT("\""));
		const int32 EndQuote = TagValue.Find(TEXT("\""), ESearchCase::IgnoreCase, ESearchDir::FromEnd);

		if (StartQuote != INDEX_NONE && EndQuote != INDEX_NONE && EndQuote > StartQuote)
		{
			FString ExtractedTag = TagValue.Mid(StartQuote + 1, EndQuote - StartQuote - 1);
			if (!ExtractedTag.IsEmpty())
			{
				const FGameplayTag GameplayTag = FGameplayTag::RequestGameplayTag(FName(*ExtractedTag), false);
				if (GameplayTag.IsValid())
				{
					return FEventId::TagToEventName(GameplayTag);
				}
				return ExtractedTag;
			}
		}

		if (!TagValue.IsEmpty() && TagValue != TEXT("None"))
		{
			const FGameplayTag GameplayTag = FGameplayTag::RequestGameplayTag(FName(*TagValue), false);
			if (GameplayTag.IsValid())
			{
				return FEventId::TagToEventName(GameplayTag);
			}
			return TagValue;
		}
	}
	return FString();
}

FString UGameEventNodeUtils::GetCurrentEventName(const UEdGraphPin* EventIdTypePin, const UEdGraphPin* EventTagPin, const UEdGraphPin* EventStringPin)
{
	if (!EventIdTypePin)
	{
		return FString();
	}

	if (IsStringEventId(EventIdTypePin))
	{
		if (EventStringPin)
		{
			return EventStringPin->GetDefaultAsString();
		}
	}
	else
	{
		if (EventTagPin)
		{
			return GetEventName(EventTagPin);
		}
	}

	return FString();
}

FName UGameEventNodeUtils::GetMultiParameterPinName(const FName PinName, const int32 Index)
{
	return Index == 0 ? PinName : FName(*FString::Printf(TEXT("%s%d"), *PinName.ToString(), Index));
}

UFunction* UGameEventNodeUtils::GetConvertFunction(const UEdGraphPin* DataTypePin)
{
	if (!DataTypePin)
	{
		return nullptr;
	}

	UClass* LibraryClass = UGameEventBlueprintLibrary::StaticClass();

	if (DataTypePin->PinType.IsArray())
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertArrayType));
	}
	if (DataTypePin->PinType.IsSet())
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertSetType));
	}
	if (DataTypePin->PinType.IsMap())
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertMapType));
	}

	const FName DataTypeCategory = DataTypePin->PinType.PinCategory;
	if (DataTypeCategory == UEdGraphSchema_K2::PC_Boolean)
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertToBoolean));
	}
	if (DataTypeCategory == UEdGraphSchema_K2::PC_Byte)
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertToByte));
	}
	if (DataTypeCategory == UEdGraphSchema_K2::PC_Int)
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertToInt));
	}
	if (DataTypeCategory == UEdGraphSchema_K2::PC_Int64)
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertToInt64));
	}
	if (DataTypeCategory == UEdGraphSchema_K2::PC_Real)
	{
		if (DataTypePin->PinType.PinSubCategory == UEdGraphSchema_K2::PC_Float)
		{
			return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertToFloat));
		}
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertToDouble));
	}
	if (DataTypeCategory == UEdGraphSchema_K2::PC_Name)
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertToName));
	}
	if (DataTypeCategory == UEdGraphSchema_K2::PC_String)
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertToString));
	}
	if (DataTypeCategory == UEdGraphSchema_K2::PC_Text)
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertToText));
	}
	if (DataTypeCategory == UEdGraphSchema_K2::PC_Struct)
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertToStruct));
	}
	if (DataTypeCategory == UEdGraphSchema_K2::PC_Object)
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertToObject));
	}
	if (DataTypeCategory == UEdGraphSchema_K2::PC_SoftObject)
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertToSoftObject));
	}
	if (DataTypeCategory == UEdGraphSchema_K2::PC_Class)
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertToClass));
	}
	if (DataTypeCategory == UEdGraphSchema_K2::PC_SoftClass)
	{
		return LibraryClass->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameEventBlueprintLibrary, ConvertToSoftClass));
	}

	return nullptr;
}

UObject* UGameEventNodeUtils::CanonicalizeSubCategoryObject(UObject* InObject)
{
	if (!InObject)
	{
		return nullptr;
	}

	if (UClass* ClassObj = Cast<UClass>(InObject))
	{
		if (const UBlueprint* OwnerBP = UBlueprint::GetBlueprintFromClass(ClassObj))
		{
			// 蓝图编辑期 SkeletonGeneratedClass 为瞬态 SKEL_* 类，统一映射到可持久化的正式 GeneratedClass
			if (OwnerBP->GeneratedClass && ClassObj == OwnerBP->SkeletonGeneratedClass)
			{
				return OwnerBP->GeneratedClass;
			}
		}
	}

	return InObject;
}
