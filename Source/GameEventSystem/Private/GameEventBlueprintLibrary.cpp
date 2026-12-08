#include "GameEventBlueprintLibrary.h"
#include "GameEventManager.h"
#include "UObject/UnrealType.h"

namespace
{
	/** 从单个 FPropertyContext 读取指定反射属性的值 */
	template<typename TProperty, typename TValue>
	bool ExtractPropertyValue(const FPropertyContext& InProp, TValue& OutValue)
	{
		if (!InProp.IsValid())
		{
			return false;
		}
		if (const TProperty* Prop = CastField<TProperty>(InProp.Property.Get()))
		{
			OutValue = Prop->GetPropertyValue(InProp.PropertyPtr);
			return true;
		}
		return false;
	}

	/** 从单个 FPropertyContext 读取对象/软对象类属性的值 */
	template<typename TProperty, typename TValue>
	bool ExtractObjectPropertyValue(const FPropertyContext& InProp, TValue& OutValue)
	{
		if (!InProp.IsValid())
		{
			return false;
		}
		if (const TProperty* Prop = CastField<TProperty>(InProp.Property.Get()))
		{
			OutValue = Prop->GetObjectPropertyValue(InProp.PropertyPtr);
			return true;
		}
		return false;
	}
}

void UGameEventBlueprintLibrary::AddListener_ByFuncName(UObject* WorldContextObject, const FString& EventName, const FString& FunctionName)
{
	if (!IsValid(WorldContextObject) || EventName.IsEmpty() || FunctionName.IsEmpty())
	{
		return;
	}

	FListenerContext Listener;
	Listener.Receiver = WorldContextObject;
	Listener.FunctionName = FunctionName;
	FGameEventManager::Get(WorldContextObject)->AddListener(FEventId(EventName), Listener);
}

void UGameEventBlueprintLibrary::AddListener_ByDelegate(UObject* WorldContextObject, const FString& EventName, const FEventPropertyDelegate& PropertyDelegate)
{
	if (!IsValid(WorldContextObject) || EventName.IsEmpty())
	{
		return;
	}

	FListenerContext Listener;
	Listener.Receiver = WorldContextObject;
	Listener.PropertyDelegate = PropertyDelegate;
	FGameEventManager::Get(WorldContextObject)->AddListener(FEventId(EventName), Listener);
}

void UGameEventBlueprintLibrary::RemoveListener(UObject* WorldContextObject, const FString& EventName)
{
	if (!IsValid(WorldContextObject) || EventName.IsEmpty())
	{
		return;
	}

	FGameEventManager::Get(WorldContextObject)->RemoveAllListenersForReceiver(FEventId(EventName), WorldContextObject);
}

void UGameEventBlueprintLibrary::ProcessEventParameters(FFrame& Stack, FEventContext& EventContext, int32 NumParams)
{
	EventContext.PropertyContexts.Reserve(NumParams);

	for (int32 i = 0; i < NumParams; ++i)
	{
		Stack.MostRecentProperty = nullptr;
		Stack.MostRecentPropertyAddress = nullptr;
		Stack.Step(Stack.Object, nullptr);

		if (Stack.MostRecentProperty != nullptr && Stack.MostRecentPropertyAddress != nullptr)
		{
			EventContext.AddPropertyContext(Stack.MostRecentProperty, Stack.MostRecentPropertyAddress);
		}
		else
		{
			EventContext.AddPropertyContext(nullptr, nullptr);
		}
	}
}

void UGameEventBlueprintLibrary::ExecuteSendEventFromThunk(FFrame& Stack, int32 NumParams)
{
	P_GET_OBJECT(UObject, WorldContextObject);
	P_GET_PROPERTY(FStrProperty, EventName);
	P_GET_UBOOL(bPinned);

	FEventContext EventContext;
	EventContext.WorldContext = WorldContextObject;
	EventContext.EventId = FEventId(EventName);
	EventContext.bPinned = bPinned;

	ProcessEventParameters(Stack, EventContext, NumParams);

	P_FINISH;
	P_NATIVE_BEGIN;
		if (IsValid(EventContext.WorldContext) && EventContext.EventId.IsValid())
		{
			FGameEventManager::Get(EventContext.WorldContext)->SendEvent(EventContext);
		}
	P_NATIVE_END;
}

void UGameEventBlueprintLibrary::SendEventParam1(UObject* WorldContextObject, const FString& EventName, const bool bPinned, const int32& ParamData) { checkNoEntry(); }
DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam1) { ExecuteSendEventFromThunk(Stack, 1); }

void UGameEventBlueprintLibrary::SendEventParam2(UObject* WorldContextObject, const FString& EventName, const bool bPinned, const int32& ParamData, const int32& ParamData1) { checkNoEntry(); }
DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam2) { ExecuteSendEventFromThunk(Stack, 2); }

void UGameEventBlueprintLibrary::SendEventParam3(UObject* WorldContextObject, const FString& EventName, const bool bPinned, const int32& ParamData, const int32& ParamData1, const int32& ParamData2) { checkNoEntry(); }
DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam3) { ExecuteSendEventFromThunk(Stack, 3); }

void UGameEventBlueprintLibrary::SendEventParam4(UObject* WorldContextObject, const FString& EventName, const bool bPinned, const int32& ParamData, const int32& ParamData1, const int32& ParamData2, const int32& ParamData3) { checkNoEntry(); }
DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam4) { ExecuteSendEventFromThunk(Stack, 4); }

void UGameEventBlueprintLibrary::SendEventParam5(UObject* WorldContextObject, const FString& EventName, const bool bPinned, const int32& ParamData, const int32& ParamData1, const int32& ParamData2, const int32& ParamData3, const int32& ParamData4) { checkNoEntry(); }
DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam5) { ExecuteSendEventFromThunk(Stack, 5); }

void UGameEventBlueprintLibrary::SendEventParam6(UObject* WorldContextObject, const FString& EventName, const bool bPinned, const int32& ParamData, const int32& ParamData1, const int32& ParamData2, const int32& ParamData3, const int32& ParamData4, const int32& ParamData5) { checkNoEntry(); }
DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam6) { ExecuteSendEventFromThunk(Stack, 6); }

void UGameEventBlueprintLibrary::SendEventParam7(UObject* WorldContextObject, const FString& EventName, const bool bPinned, const int32& ParamData, const int32& ParamData1, const int32& ParamData2, const int32& ParamData3, const int32& ParamData4, const int32& ParamData5, const int32& ParamData6) { checkNoEntry(); }
DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam7) { ExecuteSendEventFromThunk(Stack, 7); }

void UGameEventBlueprintLibrary::SendEventParam8(UObject* WorldContextObject, const FString& EventName, const bool bPinned, const int32& ParamData, const int32& ParamData1, const int32& ParamData2, const int32& ParamData3, const int32& ParamData4, const int32& ParamData5, const int32& ParamData6, const int32& ParamData7) { checkNoEntry(); }
DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam8) { ExecuteSendEventFromThunk(Stack, 8); }

void UGameEventBlueprintLibrary::SendEvent_NoParam(UObject* WorldContextObject, const FString& EventName, const bool bPinned)
{
	if (!IsValid(WorldContextObject) || EventName.IsEmpty())
	{
		return;
	}

	const FEventContextBase EventContext(EventName, WorldContextObject, bPinned);
	FGameEventManager::Get(WorldContextObject)->SendEvent(EventContext);
}

void UGameEventBlueprintLibrary::UnpinEvent(UObject* WorldContextObject, const FString& EventName)
{
	if (!IsValid(WorldContextObject) || EventName.IsEmpty())
	{
		return;
	}

	FGameEventManager::Get(WorldContextObject)->UnpinEvent(FEventId(EventName));
}

bool UGameEventBlueprintLibrary::HasEvent(UObject* WorldContextObject, const FString& EventName)
{
	if (!IsValid(WorldContextObject) || EventName.IsEmpty())
	{
		return false;
	}

	return FGameEventManager::Get(WorldContextObject)->HasEvent(FEventId(EventName));
}

int32 UGameEventBlueprintLibrary::GetEventListenerCount(UObject* WorldContextObject, const FString& EventName)
{
	if (!IsValid(WorldContextObject) || EventName.IsEmpty())
	{
		return 0;
	}

	return FGameEventManager::Get(WorldContextObject)->GetEventListenerCount(FEventId(EventName));
}

void UGameEventBlueprintLibrary::RemoveAllListenersForReceiver(UObject* Receiver)
{
	if (!IsValid(Receiver))
	{
		return;
	}

	FGameEventManager::Get(Receiver)->RemoveAllListenersForReceiver(Receiver);
}

FString UGameEventBlueprintLibrary::TagToEventName(const FGameplayTag InTag)
{
	return FEventId::TagToEventName(InTag);
}

bool UGameEventBlueprintLibrary::ConvertToBoolean(const FPropertyContext& InProp, bool& OutValue)
{
	return ExtractPropertyValue<FBoolProperty>(InProp, OutValue);
}

bool UGameEventBlueprintLibrary::ConvertToInt(const FPropertyContext& InProp, int32& OutValue)
{
	return ExtractPropertyValue<FIntProperty>(InProp, OutValue);
}

bool UGameEventBlueprintLibrary::ConvertToInt64(const FPropertyContext& InProp, int64& OutValue)
{
	return ExtractPropertyValue<FInt64Property>(InProp, OutValue);
}

bool UGameEventBlueprintLibrary::ConvertToFloat(const FPropertyContext& InProp, float& OutValue)
{
	if (ExtractPropertyValue<FFloatProperty>(InProp, OutValue))
	{
		return true;
	}
	double DoubleVal = 0.0;
	if (ExtractPropertyValue<FDoubleProperty>(InProp, DoubleVal))
	{
		OutValue = static_cast<float>(DoubleVal);
		return true;
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToDouble(const FPropertyContext& InProp, double& OutValue)
{
	if (ExtractPropertyValue<FDoubleProperty>(InProp, OutValue))
	{
		return true;
	}
	float FloatVal = 0.0f;
	if (ExtractPropertyValue<FFloatProperty>(InProp, FloatVal))
	{
		OutValue = static_cast<double>(FloatVal);
		return true;
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToByte(const FPropertyContext& InProp, uint8& OutValue)
{
	if (ExtractPropertyValue<FByteProperty>(InProp, OutValue))
	{
		return true;
	}
	if (!InProp.IsValid())
	{
		return false;
	}
	if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(InProp.Property.Get()))
	{
		if (const FNumericProperty* UnderlyingProp = EnumProp->GetUnderlyingProperty())
		{
			OutValue = static_cast<uint8>(UnderlyingProp->GetUnsignedIntPropertyValue(InProp.PropertyPtr));
			return true;
		}
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToString(const FPropertyContext& InProp, FString& OutValue)
{
	return ExtractPropertyValue<FStrProperty>(InProp, OutValue);
}

bool UGameEventBlueprintLibrary::ConvertToText(const FPropertyContext& InProp, FText& OutValue)
{
	return ExtractPropertyValue<FTextProperty>(InProp, OutValue);
}

bool UGameEventBlueprintLibrary::ConvertToName(const FPropertyContext& InProp, FName& OutValue)
{
	return ExtractPropertyValue<FNameProperty>(InProp, OutValue);
}

bool UGameEventBlueprintLibrary::ConvertToStruct(const FPropertyContext& InProp, TFieldPath<FProperty>& OutValue)
{
	checkNoEntry();
	return false;
}

DEFINE_FUNCTION(UGameEventBlueprintLibrary::execConvertToStruct)
{
	P_GET_STRUCT_REF(FPropertyContext, InProp);

	Stack.MostRecentProperty = nullptr;
	Stack.MostRecentPropertyAddress = nullptr;
	Stack.StepCompiledIn<FProperty>(nullptr);
	void* OutStructPtr = Stack.MostRecentPropertyAddress;
	FProperty* OutStructProperty = Stack.MostRecentProperty;

	P_FINISH;

	*static_cast<bool*>(RESULT_PARAM) = false;
	if (!OutStructProperty || !OutStructPtr || !InProp.IsValid())
	{
		return;
	}

	const FStructProperty* OutStructProp = CastField<FStructProperty>(OutStructProperty);
	const FStructProperty* InStructProp = CastField<FStructProperty>(InProp.Property.Get());
	if (InStructProp && OutStructProp && InStructProp->Struct == OutStructProp->Struct)
	{
		OutStructProp->Struct->CopyScriptStruct(OutStructPtr, InProp.PropertyPtr);
		*static_cast<bool*>(RESULT_PARAM) = true;
	}
}

bool UGameEventBlueprintLibrary::ConvertToObject(const FPropertyContext& InProp, UObject*& OutValue)
{
	return ExtractObjectPropertyValue<FObjectProperty>(InProp, OutValue);
}

bool UGameEventBlueprintLibrary::ConvertToSoftObject(const FPropertyContext& InProp, TSoftObjectPtr<UObject>& OutValue)
{
	return ExtractObjectPropertyValue<FSoftObjectProperty>(InProp, OutValue);
}

bool UGameEventBlueprintLibrary::ConvertToClass(const FPropertyContext& InProp, UClass*& OutValue)
{
	if (!InProp.IsValid())
	{
		return false;
	}
	if (const FClassProperty* Property = CastField<FClassProperty>(InProp.Property.Get()))
	{
		OutValue = Cast<UClass>(Property->GetObjectPropertyValue(InProp.PropertyPtr));
		return true;
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToSoftClass(const FPropertyContext& InProp, TSoftClassPtr<UObject>& OutValue)
{
	return ExtractObjectPropertyValue<FSoftClassProperty>(InProp, OutValue);
}

bool UGameEventBlueprintLibrary::ConvertArrayType(const FPropertyContext& InProp, TArray<uint8>& OutValue)
{
	checkNoEntry();
	return false;
}

DEFINE_FUNCTION(UGameEventBlueprintLibrary::execConvertArrayType)
{
	P_GET_STRUCT_REF(FPropertyContext, InProp);

	Stack.MostRecentProperty = nullptr;
	Stack.MostRecentPropertyAddress = nullptr;
	Stack.StepCompiledIn<FProperty>(nullptr);
	void* OutArrayPtr = Stack.MostRecentPropertyAddress;
	FProperty* OutArrayProperty = Stack.MostRecentProperty;

	P_FINISH;

	*static_cast<bool*>(RESULT_PARAM) = false;
	if (!InProp.IsValid() || !OutArrayProperty || !OutArrayPtr)
	{
		return;
	}

	const FArrayProperty* InArrayProp = CastField<FArrayProperty>(InProp.Property.Get());
	const FArrayProperty* OutArrayProp = CastField<FArrayProperty>(OutArrayProperty);
	if (!InArrayProp || !OutArrayProp || !InArrayProp->Inner->SameType(OutArrayProp->Inner))
	{
		return;
	}

	FScriptArrayHelper InHelper(InArrayProp, InProp.PropertyPtr);
	FScriptArrayHelper OutHelper(OutArrayProp, OutArrayPtr);
	const int32 NumElements = InHelper.Num();
	OutHelper.Resize(NumElements);

	for (int32 i = 0; i < NumElements; ++i)
	{
		OutArrayProp->Inner->CopySingleValue(OutHelper.GetRawPtr(i), InHelper.GetRawPtr(i));
	}

	*static_cast<bool*>(RESULT_PARAM) = true;
}

bool UGameEventBlueprintLibrary::ConvertSetType(const FPropertyContext& InProp, TSet<uint8>& OutValue)
{
	checkNoEntry();
	return false;
}

DEFINE_FUNCTION(UGameEventBlueprintLibrary::execConvertSetType)
{
	P_GET_STRUCT_REF(FPropertyContext, InProp);

	Stack.MostRecentProperty = nullptr;
	Stack.MostRecentPropertyAddress = nullptr;
	Stack.StepCompiledIn<FProperty>(nullptr);
	FProperty* OutProperty = Stack.MostRecentProperty;
	void* OutPropertyPtr = Stack.MostRecentPropertyAddress;

	P_FINISH;

	*static_cast<bool*>(RESULT_PARAM) = false;
	if (!InProp.IsValid() || !OutProperty || !OutPropertyPtr)
	{
		return;
	}

	const FSetProperty* InSetProp = CastField<FSetProperty>(InProp.Property.Get());
	const FSetProperty* OutSetProp = CastField<FSetProperty>(OutProperty);
	if (!InSetProp || !OutSetProp || !InSetProp->ElementProp->SameType(OutSetProp->ElementProp))
	{
		return;
	}

	FScriptSetHelper InHelper(InSetProp, InProp.PropertyPtr);
	FScriptSetHelper OutHelper(OutSetProp, OutPropertyPtr);
	OutHelper.EmptyElements();

	for (FScriptSetHelper::FIterator It(InHelper); It; ++It)
	{
		const int32 NewIndex = OutHelper.AddDefaultValue_Invalid_NeedsRehash();
		OutSetProp->ElementProp->CopySingleValue(OutHelper.GetElementPtr(NewIndex), InHelper.GetElementPtr(It));
	}

	OutHelper.Rehash();
	*static_cast<bool*>(RESULT_PARAM) = true;
}

bool UGameEventBlueprintLibrary::ConvertMapType(const FPropertyContext& InProp, TMap<uint8, uint8>& OutValue)
{
	checkNoEntry();
	return false;
}

DEFINE_FUNCTION(UGameEventBlueprintLibrary::execConvertMapType)
{
	P_GET_STRUCT_REF(FPropertyContext, InProp);

	Stack.MostRecentProperty = nullptr;
	Stack.MostRecentPropertyAddress = nullptr;
	Stack.StepCompiledIn<FProperty>(nullptr);
	FProperty* OutProperty = Stack.MostRecentProperty;
	void* OutPropertyPtr = Stack.MostRecentPropertyAddress;

	P_FINISH;

	*static_cast<bool*>(RESULT_PARAM) = false;
	if (!InProp.IsValid() || !OutProperty || !OutPropertyPtr)
	{
		return;
	}

	const FMapProperty* InMapProp = CastField<FMapProperty>(InProp.Property.Get());
	const FMapProperty* OutMapProp = CastField<FMapProperty>(OutProperty);
	if (!InMapProp || !OutMapProp ||
	    !InMapProp->KeyProp->SameType(OutMapProp->KeyProp) ||
	    !InMapProp->ValueProp->SameType(OutMapProp->ValueProp))
	{
		return;
	}

	FScriptMapHelper InHelper(InMapProp, InProp.PropertyPtr);
	FScriptMapHelper OutHelper(OutMapProp, OutPropertyPtr);
	OutHelper.EmptyValues();

	for (FScriptMapHelper::FIterator It(InHelper); It; ++It)
	{
		const int32 NewIndex = OutHelper.AddDefaultValue_Invalid_NeedsRehash();
		OutMapProp->KeyProp->CopySingleValue(OutHelper.GetKeyPtr(NewIndex), InHelper.GetKeyPtr(It));
		OutMapProp->ValueProp->CopySingleValue(OutHelper.GetValuePtr(NewIndex), InHelper.GetValuePtr(It));
	}

	OutHelper.Rehash();
	*static_cast<bool*>(RESULT_PARAM) = true;
}
