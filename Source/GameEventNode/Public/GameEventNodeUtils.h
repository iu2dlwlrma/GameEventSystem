#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "GameEventNodeTypes.h"
#include "GameEventNodeUtils.generated.h"

/**
 * Editor/UncookedOnly helper utilities for GameEventSystem K2 nodes.
 * Runtime Blueprint UFUNCTIONs live in UGameEventBlueprintLibrary (GameEventSystem Runtime module).
 */
UCLASS()
class GAMEEVENTNODE_API UGameEventNodeUtils : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	static bool IsDelegateMode(const UEdGraphPin* Pin);
	static bool IsStringEventId(const UEdGraphPin* Pin);
	static void ClearPinValue(UEdGraphPin* Pin);
	static FString GetEventName(const UEdGraphPin* Pin);
	static FString GetCurrentEventName(const UEdGraphPin* EventIdTypePin, const UEdGraphPin* EventTagPin, const UEdGraphPin* EventStringPin);
	static FName GetMultiParameterPinName(const FName PinName, const int32 Index);
	static UFunction* GetConvertFunction(const UEdGraphPin* DataTypePin);
};
