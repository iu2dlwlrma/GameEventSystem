#include "GameEventBlueprintLibrary.h"
#include "GameEventManager.h"
#include "UObject/UnrealType.h"

void UGameEventBlueprintLibrary::AddListener_ByFuncName(UObject* WorldContextObject, const FString& EventName, const FString& FunctionName)
{
	if (!IsValid(WorldContextObject) || EventName.IsEmpty() || FunctionName.IsEmpty())
	{
		return;
	}

	FListenerContext Listener;
	Listener.Receiver = WorldContextObject;
	Listener.FunctionName = FunctionName;

	if (const TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(WorldContextObject); Manager.IsValid())
	{
		Manager->AddListener(FEventId(EventName), Listener);
	}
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

	if (const TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(WorldContextObject); Manager.IsValid())
	{
		Manager->AddListener(FEventId(EventName), Listener);
	}
}

void UGameEventBlueprintLibrary::RemoveListener(UObject* WorldContextObject, const FString& EventName)
{
	if (!IsValid(WorldContextObject) || EventName.IsEmpty())
	{
		return;
	}

	if (const TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(WorldContextObject); Manager.IsValid())
	{
		Manager->RemoveAllListenersForReceiver(FEventId(EventName), WorldContextObject);
	}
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
			if (const TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(EventContext.WorldContext); Manager.IsValid())
			{
				Manager->SendEvent(EventContext);
			}
		}
	P_NATIVE_END;
}

void UGameEventBlueprintLibrary::SendEventParam1(UObject* WorldContextObject, const FString& EventName, const bool bPinned, const int32& ParamData)
{
	checkNoEntry();
}

DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam1)
{
	ExecuteSendEventFromThunk(Stack, 1);
}

void UGameEventBlueprintLibrary::SendEventParam2(UObject* WorldContextObject, const FString& EventName, const bool bPinned, const int32& ParamData, const int32& ParamData1)
{
	checkNoEntry();
}

DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam2)
{
	ExecuteSendEventFromThunk(Stack, 2);
}

void UGameEventBlueprintLibrary::SendEventParam3(UObject* WorldContextObject, const FString& EventName, const bool bPinned, const int32& ParamData, const int32& ParamData1, const int32& ParamData2)
{
	checkNoEntry();
}

DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam3)
{
	ExecuteSendEventFromThunk(Stack, 3);
}

void UGameEventBlueprintLibrary::SendEventParam4(UObject* WorldContextObject, const FString& EventName, const bool bPinned, const int32& ParamData, const int32& ParamData1, const int32& ParamData2, const int32& ParamData3)
{
	checkNoEntry();
}

DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam4)
{
	ExecuteSendEventFromThunk(Stack, 4);
}

void UGameEventBlueprintLibrary::SendEventParam5(UObject* WorldContextObject, const FString& EventName, const bool bPinned, const int32& ParamData, const int32& ParamData1, const int32& ParamData2, const int32& ParamData3, const int32& ParamData4)
{
	checkNoEntry();
}

DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam5)
{
	ExecuteSendEventFromThunk(Stack, 5);
}

void UGameEventBlueprintLibrary::SendEventParam6(
	UObject* WorldContextObject,
	const FString& EventName,
	const bool bPinned,
	const int32& ParamData,
	const int32& ParamData1,
	const int32& ParamData2,
	const int32& ParamData3,
	const int32& ParamData4,
	const int32& ParamData5)
{
	checkNoEntry();
}

DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam6)
{
	ExecuteSendEventFromThunk(Stack, 6);
}

void UGameEventBlueprintLibrary::SendEventParam7(
	UObject* WorldContextObject,
	const FString& EventName,
	const bool bPinned,
	const int32& ParamData,
	const int32& ParamData1,
	const int32& ParamData2,
	const int32& ParamData3,
	const int32& ParamData4,
	const int32& ParamData5,
	const int32& ParamData6)
{
	checkNoEntry();
}

DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam7)
{
	ExecuteSendEventFromThunk(Stack, 7);
}

void UGameEventBlueprintLibrary::SendEventParam8(
	UObject* WorldContextObject,
	const FString& EventName,
	const bool bPinned,
	const int32& ParamData,
	const int32& ParamData1,
	const int32& ParamData2,
	const int32& ParamData3,
	const int32& ParamData4,
	const int32& ParamData5,
	const int32& ParamData6,
	const int32& ParamData7)
{
	checkNoEntry();
}

DEFINE_FUNCTION(UGameEventBlueprintLibrary::execSendEventParam8)
{
	ExecuteSendEventFromThunk(Stack, 8);
}

void UGameEventBlueprintLibrary::SendEvent_NoParam(UObject* WorldContextObject, const FString& EventName, const bool bPinned)
{
	if (!IsValid(WorldContextObject) || EventName.IsEmpty())
	{
		return;
	}

	const FEventContextBase EventContext(EventName, WorldContextObject, bPinned);
	if (const TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(WorldContextObject); Manager.IsValid())
	{
		Manager->SendEvent(EventContext);
	}
}

void UGameEventBlueprintLibrary::UnpinEvent(UObject* WorldContextObject, const FString& EventName)
{
	if (!IsValid(WorldContextObject) || EventName.IsEmpty())
	{
		return;
	}

	if (const TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(WorldContextObject); Manager.IsValid())
	{
		Manager->UnpinEvent(FEventId(EventName));
	}
}

bool UGameEventBlueprintLibrary::HasEvent(UObject* WorldContextObject, const FString& EventName)
{
	if (!IsValid(WorldContextObject) || EventName.IsEmpty())
	{
		return false;
	}

	if (const TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(WorldContextObject); Manager.IsValid())
	{
		return Manager->HasEvent(FEventId(EventName));
	}

	return false;
}

int32 UGameEventBlueprintLibrary::GetEventListenerCount(UObject* WorldContextObject, const FString& EventName)
{
	if (!IsValid(WorldContextObject) || EventName.IsEmpty())
	{
		return 0;
	}

	if (const TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(WorldContextObject); Manager.IsValid())
	{
		return Manager->GetEventListenerCount(FEventId(EventName));
	}

	return 0;
}

void UGameEventBlueprintLibrary::RemoveAllListenersForReceiver(UObject* Receiver)
{
	if (!IsValid(Receiver))
	{
		return;
	}

	if (const TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(Receiver); Manager.IsValid())
	{
		Manager->RemoveAllListenersForReceiver(Receiver);
	}
}

#pragma region "Convert"

FString UGameEventBlueprintLibrary::TagToEventName(const FGameplayTag InTag)
{
	return FEventId::TagToEventName(InTag);
}

bool UGameEventBlueprintLibrary::ConvertToBoolean(const FPropertyContext& InProp, bool& OutValue)
{
	if (InProp.IsValid())
	{
		if (const FBoolProperty* Property = CastField<FBoolProperty>(InProp.Property.Get()))
		{
			OutValue = Property->GetPropertyValue(InProp.PropertyPtr);
			return true;
		}
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToInt(const FPropertyContext& InProp, int32& OutValue)
{
	if (InProp.IsValid())
	{
		if (const FIntProperty* Property = CastField<FIntProperty>(InProp.Property.Get()))
		{
			OutValue = Property->GetPropertyValue(InProp.PropertyPtr);
			return true;
		}
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToInt64(const FPropertyContext& InProp, int64& OutValue)
{
	if (InProp.IsValid())
	{
		if (const FInt64Property* Property = CastField<FInt64Property>(InProp.Property.Get()))
		{
			OutValue = Property->GetPropertyValue(InProp.PropertyPtr);
			return true;
		}
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToFloat(const FPropertyContext& InProp, float& OutValue)
{
	if (InProp.IsValid())
	{
		if (const FFloatProperty* Property = CastField<FFloatProperty>(InProp.Property.Get()))
		{
			OutValue = Property->GetPropertyValue(InProp.PropertyPtr);
			return true;
		}
		if (const FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(InProp.Property.Get()))
		{
			OutValue = static_cast<float>(DoubleProp->GetPropertyValue(InProp.PropertyPtr));
			return true;
		}
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToDouble(const FPropertyContext& InProp, double& OutValue)
{
	if (InProp.IsValid())
	{
		if (const FDoubleProperty* Property = CastField<FDoubleProperty>(InProp.Property.Get()))
		{
			OutValue = Property->GetPropertyValue(InProp.PropertyPtr);
			return true;
		}
		if (const FFloatProperty* FloatProp = CastField<FFloatProperty>(InProp.Property.Get()))
		{
			OutValue = static_cast<double>(FloatProp->GetPropertyValue(InProp.PropertyPtr));
			return true;
		}
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToByte(const FPropertyContext& InProp, uint8& OutValue)
{
	if (InProp.IsValid())
	{
		if (const FByteProperty* Property = CastField<FByteProperty>(InProp.Property.Get()))
		{
			OutValue = Property->GetPropertyValue(InProp.PropertyPtr);
			return true;
		}
		if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(InProp.Property.Get()))
		{
			if (const FNumericProperty* UnderlyingProp = EnumProp->GetUnderlyingProperty())
			{
				OutValue = static_cast<uint8>(UnderlyingProp->GetUnsignedIntPropertyValue(InProp.PropertyPtr));
				return true;
			}
		}
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToString(const FPropertyContext& InProp, FString& OutValue)
{
	if (InProp.IsValid())
	{
		if (const FStrProperty* Property = CastField<FStrProperty>(InProp.Property.Get()))
		{
			OutValue = Property->GetPropertyValue(InProp.PropertyPtr);
			return true;
		}
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToText(const FPropertyContext& InProp, FText& OutValue)
{
	if (InProp.IsValid())
	{
		if (const FTextProperty* Property = CastField<FTextProperty>(InProp.Property.Get()))
		{
			OutValue = Property->GetPropertyValue(InProp.PropertyPtr);
			return true;
		}
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToName(const FPropertyContext& InProp, FName& OutValue)
{
	if (InProp.IsValid())
	{
		if (const FNameProperty* Property = CastField<FNameProperty>(InProp.Property.Get()))
		{
			OutValue = Property->GetPropertyValue(InProp.PropertyPtr);
			return true;
		}
	}
	return false;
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
	if (!OutStructProp)
	{
		return;
	}

	const FStructProperty* InStructProp = CastField<FStructProperty>(InProp.Property.Get());
	if (InStructProp && InStructProp->Struct == OutStructProp->Struct)
	{
		OutStructProp->Struct->CopyScriptStruct(OutStructPtr, InProp.PropertyPtr);
		*static_cast<bool*>(RESULT_PARAM) = true;
	}
}

bool UGameEventBlueprintLibrary::ConvertToObject(const FPropertyContext& InProp, UObject*& OutValue)
{
	if (InProp.IsValid())
	{
		if (const FObjectProperty* Property = CastField<FObjectProperty>(InProp.Property.Get()))
		{
			OutValue = Property->GetObjectPropertyValue(InProp.PropertyPtr);
			return true;
		}
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToSoftObject(const FPropertyContext& InProp, TSoftObjectPtr<UObject>& OutValue)
{
	if (InProp.IsValid())
	{
		if (const FSoftObjectProperty* Property = CastField<FSoftObjectProperty>(InProp.Property.Get()))
		{
			OutValue = Property->GetObjectPropertyValue(InProp.PropertyPtr);
			return true;
		}
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToClass(const FPropertyContext& InProp, UClass*& OutValue)
{
	if (InProp.IsValid())
	{
		if (const FClassProperty* Property = CastField<FClassProperty>(InProp.Property.Get()))
		{
			OutValue = Cast<UClass>(Property->GetObjectPropertyValue(InProp.PropertyPtr));
			return true;
		}
	}
	return false;
}

bool UGameEventBlueprintLibrary::ConvertToSoftClass(const FPropertyContext& InProp, TSoftClassPtr<UObject>& OutValue)
{
	if (InProp.IsValid())
	{
		if (const FSoftClassProperty* Property = CastField<FSoftClassProperty>(InProp.Property.Get()))
		{
			OutValue = Property->GetObjectPropertyValue(InProp.PropertyPtr);
			return true;
		}
	}
	return false;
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

	if (!InArrayProp || !OutArrayProp)
	{
		return;
	}

	FProperty* InInnerProp = InArrayProp->Inner;
	FProperty* OutInnerProp = OutArrayProp->Inner;

	if (!InInnerProp->SameType(OutInnerProp))
	{
		return;
	}

	FScriptArrayHelper InHelper(InArrayProp, InProp.PropertyPtr);
	FScriptArrayHelper OutHelper(OutArrayProp, OutArrayPtr);

	const int32 NumElements = InHelper.Num();
	OutHelper.Resize(NumElements);

	for (int32 i = 0; i < NumElements; ++i)
	{
		void* InElementPtr = InHelper.GetRawPtr(i);
		void* OutElementPtr = OutHelper.GetRawPtr(i);
		OutInnerProp->CopySingleValue(OutElementPtr, InElementPtr);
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

	if (!InSetProp || !OutSetProp)
	{
		return;
	}

	FProperty* InElementProp = InSetProp->ElementProp;
	FProperty* OutElementProp = OutSetProp->ElementProp;

	if (!InElementProp->SameType(OutElementProp))
	{
		return;
	}

	FScriptSetHelper InHelper(InSetProp, InProp.PropertyPtr);
	FScriptSetHelper OutHelper(OutSetProp, OutPropertyPtr);

	OutHelper.EmptyElements();

	for (FScriptSetHelper::FIterator It(InHelper); It; ++It)
	{
		void* ElementPtr = InHelper.GetElementPtr(It);
		const int32 NewIndex = OutHelper.AddDefaultValue_Invalid_NeedsRehash();
		void* NewElementPtr = OutHelper.GetElementPtr(NewIndex);
		OutElementProp->CopySingleValue(NewElementPtr, ElementPtr);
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

	if (!InMapProp || !OutMapProp)
	{
		return;
	}

	FProperty* InKeyProp = InMapProp->KeyProp;
	FProperty* InValueProp = InMapProp->ValueProp;
	FProperty* OutKeyProp = OutMapProp->KeyProp;
	FProperty* OutValueProp = OutMapProp->ValueProp;

	if (!InKeyProp->SameType(OutKeyProp) || !InValueProp->SameType(OutValueProp))
	{
		return;
	}

	FScriptMapHelper InHelper(InMapProp, InProp.PropertyPtr);
	FScriptMapHelper OutHelper(OutMapProp, OutPropertyPtr);

	OutHelper.EmptyValues();

	for (FScriptMapHelper::FIterator It(InHelper); It; ++It)
	{
		void* InKeyPtr = InHelper.GetKeyPtr(It);
		void* InValuePtr = InHelper.GetValuePtr(It);

		const int32 NewIndex = OutHelper.AddDefaultValue_Invalid_NeedsRehash();
		void* OutKeyPtr = OutHelper.GetKeyPtr(NewIndex);
		void* OutValuePtr = OutHelper.GetValuePtr(NewIndex);

		OutKeyProp->CopySingleValue(OutKeyPtr, InKeyPtr);
		OutValueProp->CopySingleValue(OutValuePtr, InValuePtr);
	}

	OutHelper.Rehash();

	*static_cast<bool*>(RESULT_PARAM) = true;
}

#pragma endregion "Convert"
