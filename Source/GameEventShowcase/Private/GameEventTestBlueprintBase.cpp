#include "GameEventTestBlueprintBase.h"

void UGESBPFuncModeTestBase::ResetState()
{
	NoParamCount = 0;
	TagEventCount = 0;
	OutTagInt = 0;
	Param2Count = 0;
	OutParam2Int = 0;
	OutParam2Str.Empty();
	Param3Count = 0;
	bOutParam3Bool = false;
	OutParam3Int = 0;
	OutParam3Double = 0.0;
	Param4Count = 0;
	Param5Count = 0;
	Param6Count = 0;
	Param7Count = 0;
	Param8Count = 0;
	bOutP8Bool = false;
	OutP8Int = 0;
	OutP8Int64 = 0;
	OutP8Double = 0.0;
	OutP8Str.Empty();
	OutP8Name = NAME_None;
	OutP8Vec = FVector::ZeroVector;
	OutP8Struct = FGESSimpleStruct();

	AllLiteralsCount = 0;
	bOutLitBool = false;
	OutLitByte = 0;
	OutLitEnum = EGESTestEnum::None;
	OutLitInt = 0;
	OutLitInt64 = 0;
	OutLitDouble = 0.0;
	OutLitName = NAME_None;
	OutLitStr.Empty();

	bOutHasStringEvent = false;
	OutStringListenerCount = -1;
	bOutHasTagEvent = false;
	OutTagListenerCount = -1;
	PinnedTagCount = 0;
	OutPinnedTagText.Empty();
}

void UGESBPDelegateModeTestBase::PrepareDefaultInputsAndResetOutputs()
{
	bInBool = true;
	InByte = 219;
	InEnum = EGESTestEnum::Delta;
	InInt = -987654;
	InInt64 = 9000000001234LL;
	InDouble = 3.1415926535;
	InName = FName(TEXT("BP_Delegate_Name"));
	InString = TEXT("蓝图Delegate测试_Unicode");
	InText = FText::FromString(TEXT("Delegate本地化文本_42"));
	InTag = TAG_GESTest_Payload_Alpha;
	InVector = FVector(12.5, -34.25, 56.75);
	InVector2D = FVector2D(8.5, -16.25);
	InRotator = FRotator(15.0, 90.0, -45.0);
	InTransform = FTransform(FRotator(10.0, 20.0, 30.0).Quaternion(), FVector(100.0, 200.0, 300.0), FVector(2.0, 2.0, 2.0));
	InColor = FColor(12, 34, 56, 255);
	InLinearColor = FLinearColor(0.25f, 0.5f, 0.75f, 1.0f);

	InSimpleStruct = FGESSimpleStruct(303, TEXT("DelegateSimple"), true);

	InComplexStruct = FGESComplexStruct();
	InComplexStruct.Id = 404;
	InComplexStruct.Name = TEXT("DelegateComplex");
	InComplexStruct.EnumVal = EGESTestEnum::Gamma;
	InComplexStruct.Position = FVector(1.5, 2.5, 3.5);
	InComplexStruct.Rotation = FRotator(5.0, 10.0, 15.0);
	InComplexStruct.Color = FLinearColor(0.1f, 0.2f, 0.3f, 1.0f);
	InComplexStruct.IntList = { 10, 20, 30 };
	InComplexStruct.ScoreMap = { { TEXT("HP"), 99.5f }, { TEXT("MP"), 45.25f } };

	InNestedStruct = FGESNestedStruct();
	InNestedStruct.SimpleItem = FGESSimpleStruct(11, TEXT("NestedInner"), true);
	InNestedStruct.ComplexItem = InComplexStruct;
	InNestedStruct.StructArray = { FGESSimpleStruct(1, TEXT("A"), true), FGESSimpleStruct(2, TEXT("B"), false) };
	InNestedStruct.Tag = TAG_GESTest_Payload_Beta;

	UGESTestObject* SampleObj = NewObject<UGESTestObject>(this);
	SampleObj->ObjectId = 505;
	SampleObj->ObjectName = TEXT("DelegateObj");
	InObject = SampleObj;
	InSoftObject = TSoftObjectPtr<UObject>(UGESTestObject::StaticClass());
	InClass = UGESChildTestObject::StaticClass();
	InSoftClass = TSoftClassPtr<UObject>(UGESChildTestObject::StaticClass());

	InIntArray = { -5, 0, 42, 999 };
	InStringArray = { TEXT("Alpha"), TEXT("中文"), TEXT("") };
	InStructArray = { FGESSimpleStruct(7, TEXT("S7"), true), FGESSimpleStruct(8, TEXT("S8"), false) };
	InIntSet = { 100, 200, 300 };
	InStringSet = { TEXT("SetA"), TEXT("SetB") };
	InStringIntMap = { { TEXT("One"), 1 }, { TEXT("Two"), 2 } };
	InStringStructMap = { { TEXT("First"), FGESSimpleStruct(9, TEXT("M9"), true) } };

	// 清空输出字段
	bOutBool = false;
	OutByte = 0;
	OutEnum = EGESTestEnum::None;
	OutInt = 0;
	OutInt64 = 0;
	OutDouble = 0.0;
	OutName = NAME_None;
	OutString.Empty();
	OutText = FText::GetEmpty();
	OutTag = FGameplayTag();
	OutVector = FVector::ZeroVector;
	OutVector2D = FVector2D::ZeroVector;
	OutRotator = FRotator::ZeroRotator;
	OutTransform = FTransform::Identity;
	OutColor = FColor::Black;
	OutLinearColor = FLinearColor::Black;
	OutSimpleStruct = FGESSimpleStruct();
	OutComplexStruct = FGESComplexStruct();
	OutNestedStruct = FGESNestedStruct();
	OutObject = nullptr;
	OutSoftObject.Reset();
	OutClass = nullptr;
	OutSoftClass.Reset();
	OutIntArray.Empty();
	OutStringArray.Empty();
	OutStructArray.Empty();
	OutIntSet.Empty();
	OutStringSet.Empty();
	OutStringIntMap.Empty();
	OutStringStructMap.Empty();

	NoParamDelegateCount = 0;
	Multi3Count = 0;
	OutMulti3Int = 0;
	OutMulti3Str.Empty();
	OutMulti3Struct = FGESSimpleStruct();
	Multi8Count = 0;
	bOutM8Bool = false;
	OutM8Byte = 0;
	OutM8Int = 0;
	OutM8Int64 = 0;
	OutM8Double = 0.0;
	OutM8Str.Empty();
	OutM8Vec = FVector::ZeroVector;
	OutM8Struct = FGESSimpleStruct();

	TagDelegateCount = 0;
	OutTagDelStr.Empty();
	OutTagDelInt = 0;
	PinnedDelegateCount = 0;
	OutPinnedDelStr.Empty();
	OutPinnedDelArray.Empty();
	UserStructCount = 0;
	UserEnumCount = 0;
}

void UGESBPCrossLayerTestBase::PrepareDefaultInputsAndResetOutputs()
{
	bSendBool = true;
	SendInt = 777;
	SendInt64 = 8888888888LL;
	SendDouble = 2.718281828;
	SendString = TEXT("FromBlueprintToCpp_你好");
	SendName = FName(TEXT("BP2CppName"));
	SendVector = FVector(1.0, 2.0, 3.0);
	SendSimpleStruct = FGESSimpleStruct(606, TEXT("CrossSimple"), true);

	SendComplexStruct = FGESComplexStruct();
	SendComplexStruct.Id = 707;
	SendComplexStruct.Name = TEXT("CrossComplex");
	SendComplexStruct.EnumVal = EGESTestEnum::Beta;
	SendComplexStruct.Position = FVector(9.0, 8.0, 7.0);
	SendComplexStruct.Rotation = FRotator(1.0, 2.0, 3.0);
	SendComplexStruct.Color = FLinearColor(0.8f, 0.6f, 0.4f, 1.0f);
	SendComplexStruct.IntList = { 3, 6, 9 };
	SendComplexStruct.ScoreMap = { { TEXT("Atk"), 55.5f } };

	SendEnum = EGESTestEnum::Epsilon;
	UGESTestObject* Obj = NewObject<UGESTestObject>(this);
	Obj->ObjectId = 808;
	Obj->ObjectName = TEXT("BPToCppObj");
	SendObject = Obj;

	SendIntArray = { 11, 22, 33 };
	SendStringSet = { TEXT("BPKey1"), TEXT("BPKey2") };
	SendStringIntMap = { { TEXT("Score"), 100 }, { TEXT("Level"), 5 } };

	// 清空输出字段
	FuncPrimCount = 0;
	bOutFuncBool = false;
	OutFuncInt = 0;
	OutFuncInt64 = 0;
	OutFuncDouble = 0.0;
	OutFuncStr.Empty();
	OutFuncName = NAME_None;
	OutFuncText = FText::GetEmpty();

	FuncComplexCount = 0;
	OutFuncVec = FVector::ZeroVector;
	OutFuncEnum = EGESTestEnum::None;
	OutFuncComplexStruct = FGESComplexStruct();
	OutFuncObj = nullptr;
	OutFuncIntArray.Empty();
	OutFuncStrSet.Empty();
	OutFuncStrIntMap.Empty();

	FuncTagCount = 0;
	OutFuncTagInt = 0;
	OutFuncTagStr.Empty();

	FuncPinnedCount = 0;
	OutFuncPinnedStr.Empty();
	OutFuncPinnedStruct = FGESSimpleStruct();

	DelFloatToDoubleCount = 0;
	OutDelDoubleFromFloat = 0.0;

	DelEnumToByteCount = 0;
	OutDelByteFromEnum = 0;

	DelContainersCount = 0;
	OutDelStructArray.Empty();
	OutDelIntSet.Empty();
	OutDelStrIntMap.Empty();

	DelPinnedCount = 0;
	OutDelPinnedStr.Empty();
	OutDelPinnedInt = 0;
}

void UGESBPMultiSenderTestBase::PrepareDefaultInputs()
{
	InBroadcastInt = 2026;
	InBroadcastMsg = TEXT("From_BP_Sender_跨蓝图广播");
	InBroadcastVec = FVector(10.0, 20.0, 30.0);
	InBroadcastArr = { 101, 202, 303 };
	InPinnedMsg = TEXT("CrossBP_Pinned_Sticky_Payload");
}

void UGESBPMultiListenerTestBase::ResetOutputs()
{
	BroadcastCount = 0;
	OutInt = 0;
	OutMsg.Empty();
	OutVec = FVector::ZeroVector;
	OutArr.Empty();
	RelayCount = 0;
	OutRelayMsg.Empty();
	OutRelaySeq = 0;
	PinnedCount = 0;
	OutPinnedMsg.Empty();
}
