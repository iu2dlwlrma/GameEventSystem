#include "GameEventTestTypes.h"
#include "GameEventBlueprintLibrary.h"

DEFINE_LOG_CATEGORY(LogGESRuntimeTest);

UE_DEFINE_GAMEPLAY_TAG(TAG_GESTest_Cpp_TagEvent, "GESTest.Cpp.TagEvent");
UE_DEFINE_GAMEPLAY_TAG(TAG_GESTest_BP_FuncTag, "GESTest.BP.FuncTag");
UE_DEFINE_GAMEPLAY_TAG(TAG_GESTest_BP_DelegateTag, "GESTest.BP.DelegateTag");
UE_DEFINE_GAMEPLAY_TAG(TAG_GESTest_BP_PinnedTag, "GESTest.BP.PinnedTag");
UE_DEFINE_GAMEPLAY_TAG(TAG_GESTest_Cross_CppToBP_Tag, "GESTest.Cross.CppToBP.Tag");
UE_DEFINE_GAMEPLAY_TAG(TAG_GESTest_Cross_BPToCpp_Tag, "GESTest.Cross.BPToCpp.Tag");
UE_DEFINE_GAMEPLAY_TAG(TAG_GESTest_Payload_Alpha, "GESTest.Payload.Alpha");
UE_DEFINE_GAMEPLAY_TAG(TAG_GESTest_Payload_Beta, "GESTest.Payload.Beta");

void UGESCppTestReceiver::ResetState()
{
	ReceivedCount = 0;
	SecondCallbackCount = 0;
	AtomicCount.store(0);

	LastBool = false;
	LastInt8 = 0;
	LastUInt8 = 0;
	LastInt16 = 0;
	LastUInt16 = 0;
	LastInt32 = 0;
	LastUInt32 = 0;
	LastInt64 = 0;
	LastUInt64 = 0;
	LastFloat = 0.0f;
	LastDouble = 0.0;

	LastString.Empty();
	LastName = NAME_None;
	LastText = FText::GetEmpty();
	LastGameplayTag = FGameplayTag();

	LastVector = FVector::ZeroVector;
	LastVector2D = FVector2D::ZeroVector;
	LastVector4 = FVector4::Zero();
	LastRotator = FRotator::ZeroRotator;
	LastQuat = FQuat::Identity;
	LastTransform = FTransform::Identity;
	LastColor = FColor::Black;
	LastLinearColor = FLinearColor::Black;
	LastGuid.Invalidate();

	LastTestEnum = EGESTestEnum::None;
	LastOtherEnum = EGESOtherEnum::Zero;
	LastLegacyEnum = EGESLegacyEnum::First;
	LastBoundaryEnum = EGESBoundaryEnum::MinValue;
	LastNonBPEnum8 = EGESNonBPEnum8::V0;
	LastNonBPEnum16 = EGESNonBPEnum16::V0;
	LastNonBPEnum32 = EGESNonBPEnum32::V0;
	LastNonBPEnum64 = EGESNonBPEnum64::V0;

	LastSimpleStruct = FGESSimpleStruct();
	LastOtherStruct = FGESOtherStruct();
	LastComplexStruct = FGESComplexStruct();
	LastNestedStruct = FGESNestedStruct();
	LastObjectHolderStruct = FGESObjectHolderStruct();

	LastUObject.Reset();
	bLastUObjectWasNull = false;
	LastTestObject.Reset();
	bLastTestObjectWasNull = false;
	LastChildObject.Reset();
	LastClass = nullptr;
	LastSoftObject.Reset();
	LastSoftClass.Reset();

	LastIntArray.Empty();
	LastStringArray.Empty();
	LastStructArray.Empty();
	LastObjectArray.Empty();
	LastEnumArray.Empty();
	LastIntSet.Empty();
	LastStringSet.Empty();
	LastStringIntMap.Empty();
	LastIntFloatMap.Empty();
	LastStringStructMap.Empty();
	LastIntObjectMap.Empty();

	LastDelegateParamCount = -1;
	LastDelegateFirstInt = 0;
	LastDelegateSecondString.Empty();
}

void UGESCppTestReceiver::OnBool(bool bVal) { ReceivedCount++; AtomicCount.fetch_add(1); LastBool = bVal; }
void UGESCppTestReceiver::OnInt8(int8 Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastInt8 = Val; }
void UGESCppTestReceiver::OnUInt8(uint8 Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastUInt8 = Val; }
void UGESCppTestReceiver::OnInt16(int16 Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastInt16 = Val; }
void UGESCppTestReceiver::OnUInt16(uint16 Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastUInt16 = Val; }
void UGESCppTestReceiver::OnInt32(int32 Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastInt32 = Val; }
void UGESCppTestReceiver::OnUInt32(uint32 Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastUInt32 = Val; }
void UGESCppTestReceiver::OnInt64(int64 Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastInt64 = Val; }
void UGESCppTestReceiver::OnUInt64(uint64 Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastUInt64 = Val; }
void UGESCppTestReceiver::OnFloat(float Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastFloat = Val; }
void UGESCppTestReceiver::OnDouble(double Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastDouble = Val; }

void UGESCppTestReceiver::OnString(const FString& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastString = Val; }
void UGESCppTestReceiver::OnName(const FName& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastName = Val; }
void UGESCppTestReceiver::OnText(const FText& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastText = Val; }
void UGESCppTestReceiver::OnGameplayTag(const FGameplayTag& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastGameplayTag = Val; }

void UGESCppTestReceiver::OnVector(const FVector& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastVector = Val; }
void UGESCppTestReceiver::OnVector2D(const FVector2D& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastVector2D = Val; }
void UGESCppTestReceiver::OnVector4(const FVector4& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastVector4 = Val; }
void UGESCppTestReceiver::OnRotator(const FRotator& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastRotator = Val; }
void UGESCppTestReceiver::OnQuat(const FQuat& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastQuat = Val; }
void UGESCppTestReceiver::OnTransform(const FTransform& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastTransform = Val; }
void UGESCppTestReceiver::OnColor(const FColor& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastColor = Val; }
void UGESCppTestReceiver::OnLinearColor(const FLinearColor& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastLinearColor = Val; }
void UGESCppTestReceiver::OnGuid(const FGuid& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastGuid = Val; }

void UGESCppTestReceiver::OnTestEnum(EGESTestEnum Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastTestEnum = Val; }
void UGESCppTestReceiver::OnOtherEnum(EGESOtherEnum Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastOtherEnum = Val; }
void UGESCppTestReceiver::OnLegacyEnum(TEnumAsByte<EGESLegacyEnum::Type> Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastLegacyEnum = Val; }
void UGESCppTestReceiver::OnBoundaryEnum(EGESBoundaryEnum Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastBoundaryEnum = Val; }
void UGESCppTestReceiver::OnNonBPEnum8(EGESNonBPEnum8 Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastNonBPEnum8 = Val; }
void UGESCppTestReceiver::OnNonBPEnum16(EGESNonBPEnum16 Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastNonBPEnum16 = Val; }
void UGESCppTestReceiver::OnNonBPEnum32(EGESNonBPEnum32 Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastNonBPEnum32 = Val; }
void UGESCppTestReceiver::OnNonBPEnum64(EGESNonBPEnum64 Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastNonBPEnum64 = Val; }

void UGESCppTestReceiver::OnSimpleStruct(const FGESSimpleStruct& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastSimpleStruct = Val; }
void UGESCppTestReceiver::OnOtherStruct(const FGESOtherStruct& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastOtherStruct = Val; }
void UGESCppTestReceiver::OnComplexStruct(const FGESComplexStruct& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastComplexStruct = Val; }
void UGESCppTestReceiver::OnNestedStruct(const FGESNestedStruct& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastNestedStruct = Val; }
void UGESCppTestReceiver::OnObjectHolderStruct(const FGESObjectHolderStruct& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastObjectHolderStruct = Val; }

void UGESCppTestReceiver::OnUObject(UObject* Val)
{
	ReceivedCount++;
	AtomicCount.fetch_add(1);
	LastUObject = Val;
	bLastUObjectWasNull = (Val == nullptr);
}

void UGESCppTestReceiver::OnTestObject(UGESTestObject* Val)
{
	ReceivedCount++;
	AtomicCount.fetch_add(1);
	LastTestObject = Val;
	bLastTestObjectWasNull = (Val == nullptr);
}

void UGESCppTestReceiver::OnChildObject(UGESChildTestObject* Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastChildObject = Val; }
void UGESCppTestReceiver::OnClass(UClass* Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastClass = Val; }
void UGESCppTestReceiver::OnSoftObject(TSoftObjectPtr<UObject> Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastSoftObject = Val; }
void UGESCppTestReceiver::OnSoftClass(TSoftClassPtr<UObject> Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastSoftClass = Val; }

void UGESCppTestReceiver::OnIntArray(const TArray<int32>& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastIntArray = Val; }
void UGESCppTestReceiver::OnStringArray(const TArray<FString>& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastStringArray = Val; }
void UGESCppTestReceiver::OnStructArray(const TArray<FGESSimpleStruct>& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastStructArray = Val; }

void UGESCppTestReceiver::OnObjectArray(const TArray<UGESTestObject*>& Val)
{
	ReceivedCount++;
	AtomicCount.fetch_add(1);
	LastObjectArray.Reset(Val.Num());
	for (UGESTestObject* Obj : Val)
	{
		LastObjectArray.Add(Obj);
	}
}

void UGESCppTestReceiver::OnEnumArray(const TArray<EGESTestEnum>& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastEnumArray = Val; }
void UGESCppTestReceiver::OnIntSet(const TSet<int32>& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastIntSet = Val; }
void UGESCppTestReceiver::OnStringSet(const TSet<FString>& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastStringSet = Val; }
void UGESCppTestReceiver::OnStringIntMap(const TMap<FString, int32>& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastStringIntMap = Val; }
void UGESCppTestReceiver::OnIntFloatMap(const TMap<int32, float>& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastIntFloatMap = Val; }
void UGESCppTestReceiver::OnStringStructMap(const TMap<FString, FGESSimpleStruct>& Val) { ReceivedCount++; AtomicCount.fetch_add(1); LastStringStructMap = Val; }

void UGESCppTestReceiver::OnIntObjectMap(const TMap<int32, UGESTestObject*>& Val)
{
	ReceivedCount++;
	AtomicCount.fetch_add(1);
	LastIntObjectMap.Reset();
	for (const TPair<int32, UGESTestObject*>& Pair : Val)
	{
		LastIntObjectMap.Add(Pair.Key, Pair.Value);
	}
}

void UGESCppTestReceiver::OnNoParam() { ReceivedCount++; AtomicCount.fetch_add(1); }
void UGESCppTestReceiver::OnNoParamSecond() { SecondCallbackCount++; AtomicCount.fetch_add(1); }

void UGESCppTestReceiver::OnTwoParam(int32 A, const FString& B)
{
	ReceivedCount++;
	AtomicCount.fetch_add(1);
	LastInt32 = A;
	LastString = B;
}

void UGESCppTestReceiver::OnThreeParam(int32 A, const FString& B, bool bC)
{
	ReceivedCount++;
	AtomicCount.fetch_add(1);
	LastInt32 = A;
	LastString = B;
	LastBool = bC;
}

void UGESCppTestReceiver::OnFourParam(bool P0, int32 P1, float P2, const FString& P3)
{
	ReceivedCount++;
	AtomicCount.fetch_add(1);
	LastBool = P0;
	LastInt32 = P1;
	LastFloat = P2;
	LastString = P3;
}

void UGESCppTestReceiver::OnFiveParam(bool P0, int32 P1, float P2, const FString& P3, const FName& P4)
{
	ReceivedCount++;
	AtomicCount.fetch_add(1);
	LastBool = P0;
	LastInt32 = P1;
	LastFloat = P2;
	LastString = P3;
	LastName = P4;
}

void UGESCppTestReceiver::OnSixParam(bool P0, int32 P1, float P2, const FString& P3, const FName& P4, const FVector& P5)
{
	ReceivedCount++;
	AtomicCount.fetch_add(1);
	LastBool = P0;
	LastInt32 = P1;
	LastFloat = P2;
	LastString = P3;
	LastName = P4;
	LastVector = P5;
}

void UGESCppTestReceiver::OnSevenParam(bool P0, int32 P1, float P2, const FString& P3, const FName& P4, const FVector& P5, EGESTestEnum P6)
{
	ReceivedCount++;
	AtomicCount.fetch_add(1);
	LastBool = P0;
	LastInt32 = P1;
	LastFloat = P2;
	LastString = P3;
	LastName = P4;
	LastVector = P5;
	LastTestEnum = P6;
}

void UGESCppTestReceiver::OnEightParam(bool P0, int32 P1, int64 P2, double P3, const FString& P4, const FName& P5, const FVector& P6, const FGESSimpleStruct& P7)
{
	ReceivedCount++;
	AtomicCount.fetch_add(1);
	LastBool = P0;
	LastInt32 = P1;
	LastInt64 = P2;
	LastDouble = P3;
	LastString = P4;
	LastName = P5;
	LastVector = P6;
	LastSimpleStruct = P7;
}

int32 UGESCppTestReceiver::OnReturnAndOutParam(int32 InValue, int32& OutValue)
{
	ReceivedCount++;
	AtomicCount.fetch_add(1);
	LastInt32 = InValue;
	OutValue = InValue * 2;
	return InValue + 1;
}

void UGESCppTestReceiver::OnRefParam(int32& RefValue)
{
	ReceivedCount++;
	AtomicCount.fetch_add(1);
	LastInt32 = RefValue;
}

void UGESCppTestReceiver::OnPropertyDelegate(const TArray<FPropertyContext>& Properties)
{
	ReceivedCount++;
	AtomicCount.fetch_add(1);
	LastDelegateParamCount = Properties.Num();

	if (Properties.Num() >= 1)
	{
		UGameEventBlueprintLibrary::ConvertToInt(Properties[0], LastDelegateFirstInt);
	}
	if (Properties.Num() >= 2)
	{
		UGameEventBlueprintLibrary::ConvertToString(Properties[1], LastDelegateSecondString);
	}
}
