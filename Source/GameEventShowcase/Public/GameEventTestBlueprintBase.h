#pragma once

#include "CoreMinimal.h"
#include "GameEventTestTypes.h"
#include "GameEventTestBlueprintBase.generated.h"

/** 蓝图 FunctionName 模式测试基类，供 BP_EventTest_FuncMode 继承并用真实 K2 节点实现 */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API UGESBPFuncModeTestBase : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override
	{
		return HasAnyFlags(RF_ClassDefaultObject) ? nullptr : (GetOuter() ? GetOuter()->GetWorld() : nullptr);
	}

	/** 重置所有接收计数与输出快照 */
	void ResetState();

	// 供蓝图事件图调用的测试入口（由 BP_EventTest_FuncMode 使用 GameEventSystem K2 节点实现）
	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_RegisterAllListeners();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_SendAllFuncEvents();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_QueryEventState();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_SendPinnedTagEvent();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_RegisterLatePinnedTagListener();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_UnpinTagEvent();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_RemoveSingleListener();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_RemoveAllListeners();

	// 供蓝图发送端读取的输入数据
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input")
	int32 InTagInt = 2026;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input")
	FString InPinnedText = TEXT("BP_Pinned_Tag_Payload");

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input")
	FVector InVec = FVector(11.0, 22.0, 33.0);

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input")
	FGESSimpleStruct InSimpleStruct = FGESSimpleStruct(808, TEXT("FuncStruct8"), true);

	// FunctionName 模式各回调的接收结果快照
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 NoParamCount = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 TagEventCount = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 OutTagInt = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 Param2Count = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 OutParam2Int = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	FString OutParam2Str;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 Param3Count = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	bool bOutParam3Bool = false;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 OutParam3Int = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	double OutParam3Double = 0.0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 Param4Count = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 Param5Count = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 Param6Count = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 Param7Count = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 Param8Count = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	bool bOutP8Bool = false;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 OutP8Int = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int64 OutP8Int64 = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	double OutP8Double = 0.0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	FString OutP8Str;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	FName OutP8Name = NAME_None;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	FVector OutP8Vec = FVector::ZeroVector;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	FGESSimpleStruct OutP8Struct;

	// 未连线字面量默认参数测试输出（覆盖 MakeLiteral* 与 EnumLiteral 节点展开）
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 AllLiteralsCount = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	bool bOutLitBool = false;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	uint8 OutLitByte = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	EGESTestEnum OutLitEnum = EGESTestEnum::None;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 OutLitInt = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int64 OutLitInt64 = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	double OutLitDouble = 0.0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	FName OutLitName = NAME_None;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	FString OutLitStr;

	// HasEvent / GetEventListenerCount / Pinned 查询输出
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	bool bOutHasStringEvent = false;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 OutStringListenerCount = -1;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	bool bOutHasTagEvent = false;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 OutTagListenerCount = -1;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	int32 PinnedTagCount = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output")
	FString OutPinnedTagText;
};

/** 蓝图 Delegate 模式与全数据结构测试基类，供 BP_EventTest_DelegateMode 继承并实现 */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API UGESBPDelegateModeTestBase : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override
	{
		return HasAnyFlags(RF_ClassDefaultObject) ? nullptr : (GetOuter() ? GetOuter()->GetWorld() : nullptr);
	}

	/** 初始化默认输入数据并清空全部输出快照 */
	void PrepareDefaultInputsAndResetOutputs();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_RegisterAllDelegateListeners();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_SendAllDelegateEvents();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_SendPinnedDelegateEvent();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_RegisterLatePinnedDelegateListener();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_UnpinDelegateEvent();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_RemoveAllListeners();

	// 全部蓝图支持类型的输入字段
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") bool bInBool = true;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") uint8 InByte = 219;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") EGESTestEnum InEnum = EGESTestEnum::Delta;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") int32 InInt = -987654;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") int64 InInt64 = 9000000001234LL;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") double InDouble = 3.1415926535;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") FName InName = FName(TEXT("BP_Delegate_Name"));
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") FString InString = TEXT("蓝图Delegate测试_Unicode_🚀");
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") FText InText;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") FGameplayTag InTag;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") FVector InVector = FVector(12.5, -34.25, 56.75);
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") FVector2D InVector2D = FVector2D(8.5, -16.25);
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") FRotator InRotator = FRotator(15.0, 90.0, -45.0);
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") FTransform InTransform;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") FColor InColor = FColor(12, 34, 56, 255);
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") FLinearColor InLinearColor = FLinearColor(0.25f, 0.5f, 0.75f, 1.0f);
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") FGESSimpleStruct InSimpleStruct;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") FGESComplexStruct InComplexStruct;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") FGESNestedStruct InNestedStruct;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") TObjectPtr<UObject> InObject = nullptr;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") TSoftObjectPtr<UObject> InSoftObject;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") TObjectPtr<UClass> InClass = nullptr;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") TSoftClassPtr<UObject> InSoftClass;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") TArray<int32> InIntArray;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") TArray<FString> InStringArray;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") TArray<FGESSimpleStruct> InStructArray;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") TSet<int32> InIntSet;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") TSet<FString> InStringSet;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") TMap<FString, int32> InStringIntMap;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|Input") TMap<FString, FGESSimpleStruct> InStringStructMap;

	// 全部蓝图支持类型的输出字段
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") bool bOutBool = false;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") uint8 OutByte = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") EGESTestEnum OutEnum = EGESTestEnum::None;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") int32 OutInt = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") int64 OutInt64 = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") double OutDouble = 0.0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FName OutName = NAME_None;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FString OutString;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FText OutText;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FGameplayTag OutTag;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FVector OutVector = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FVector2D OutVector2D = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FRotator OutRotator = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FTransform OutTransform;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FColor OutColor = FColor::Black;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FLinearColor OutLinearColor = FLinearColor::Black;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FGESSimpleStruct OutSimpleStruct;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FGESComplexStruct OutComplexStruct;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FGESNestedStruct OutNestedStruct;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") TObjectPtr<UObject> OutObject = nullptr;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") TSoftObjectPtr<UObject> OutSoftObject;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") TObjectPtr<UClass> OutClass = nullptr;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") TSoftClassPtr<UObject> OutSoftClass;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") TArray<int32> OutIntArray;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") TArray<FString> OutStringArray;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") TArray<FGESSimpleStruct> OutStructArray;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") TSet<int32> OutIntSet;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") TSet<FString> OutStringSet;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") TMap<FString, int32> OutStringIntMap;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") TMap<FString, FGESSimpleStruct> OutStringStructMap;

	// 特殊场景：0 参数、3 参数、8 参数、Tag、Pinned、用户自定义结构体/枚举计数
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") int32 NoParamDelegateCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") int32 Multi3Count = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") int32 OutMulti3Int = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FString OutMulti3Str;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FGESSimpleStruct OutMulti3Struct;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") int32 Multi8Count = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") bool bOutM8Bool = false;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") uint8 OutM8Byte = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") int32 OutM8Int = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") int64 OutM8Int64 = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") double OutM8Double = 0.0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FString OutM8Str;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FVector OutM8Vec = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FGESSimpleStruct OutM8Struct;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") int32 TagDelegateCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FString OutTagDelStr;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") int32 OutTagDelInt = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") int32 PinnedDelegateCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") FString OutPinnedDelStr;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") TArray<int32> OutPinnedDelArray;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") int32 UserStructCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|Output") int32 UserEnumCount = 0;
};

/** 跨层互通（C++ <-> 蓝图）测试基类，供 BP_EventTest_CrossLayer 继承并实现 */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API UGESBPCrossLayerTestBase : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override
	{
		return HasAnyFlags(RF_ClassDefaultObject) ? nullptr : (GetOuter() ? GetOuter()->GetWorld() : nullptr);
	}

	/** 初始化蓝图发往 C++ 的输入数据并重置接收输出快照 */
	void PrepareDefaultInputsAndResetOutputs();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_RegisterCppToBPListeners();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_RegisterLatePinnedFromCppListeners();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_SendEventsToCpp();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_SendPinnedEventToCpp();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest")
	void BP_RemoveAllListeners();

	// 蓝图发往 C++ 的输入字段
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|BPToCpp") bool bSendBool = true;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|BPToCpp") int32 SendInt = 777;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|BPToCpp") int64 SendInt64 = 8888888888LL;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|BPToCpp") double SendDouble = 2.718281828;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|BPToCpp") FString SendString = TEXT("FromBlueprintToCpp_你好");
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|BPToCpp") FName SendName = FName(TEXT("BP2CppName"));
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|BPToCpp") FVector SendVector = FVector(1.0, 2.0, 3.0);
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|BPToCpp") FGESSimpleStruct SendSimpleStruct;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|BPToCpp") FGESComplexStruct SendComplexStruct;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|BPToCpp") EGESTestEnum SendEnum = EGESTestEnum::Epsilon;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|BPToCpp") TObjectPtr<UGESTestObject> SendObject = nullptr;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|BPToCpp") TArray<int32> SendIntArray;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|BPToCpp") TSet<FString> SendStringSet;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|BPToCpp") TMap<FString, int32> SendStringIntMap;

	// C++ -> BP（FunctionName 模式）接收输出
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") int32 FuncPrimCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") bool bOutFuncBool = false;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") int32 OutFuncInt = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") int64 OutFuncInt64 = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") double OutFuncDouble = 0.0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") FString OutFuncStr;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") FName OutFuncName = NAME_None;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") FText OutFuncText;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") int32 FuncComplexCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") FVector OutFuncVec = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") EGESTestEnum OutFuncEnum = EGESTestEnum::None;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") FGESComplexStruct OutFuncComplexStruct;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") TObjectPtr<UGESTestObject> OutFuncObj = nullptr;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") TArray<int32> OutFuncIntArray;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") TSet<FString> OutFuncStrSet;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") TMap<FString, int32> OutFuncStrIntMap;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") int32 FuncTagCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") int32 OutFuncTagInt = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") FString OutFuncTagStr;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") int32 FuncPinnedCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") FString OutFuncPinnedStr;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") FGESSimpleStruct OutFuncPinnedStruct;

	// C++ -> BP（Delegate 模式）接收输出
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") int32 DelFloatToDoubleCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") double OutDelDoubleFromFloat = 0.0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") int32 DelEnumToByteCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") uint8 OutDelByteFromEnum = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") int32 DelContainersCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") TArray<FGESSimpleStruct> OutDelStructArray;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") TSet<int32> OutDelIntSet;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") TMap<FString, int32> OutDelStrIntMap;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") int32 DelPinnedCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") FString OutDelPinnedStr;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|CppToBP") int32 OutDelPinnedInt = 0;
};

/** 跨多蓝图独立发送端测试基类（由 BP_EventTest_MultiBP_Sender 仅使用 SendEvent/UnpinEvent K2 节点实现，本蓝图内不含 AddListener） */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API UGESBPMultiSenderTestBase : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override
	{
		return HasAnyFlags(RF_ClassDefaultObject) ? nullptr : (GetOuter() ? GetOuter()->GetWorld() : nullptr);
	}

	/** 重置发送端默认测试载荷 */
	void PrepareDefaultInputs();

	/** 通过跨蓝图 K2Node_SendEvent 派发多参数广播事件（引脚签名来自其他蓝图缓存） */
	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest|MultiBP")
	void BP_SendMultiBPBroadcast();

	/** 通过跨蓝图 K2Node_SendEvent 派发 Pinned 粘性事件 */
	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest|MultiBP")
	void BP_SendMultiBPPinned();

	/** 通过 K2Node_UnpinEvent 取消跨蓝图 Pinned 事件 */
	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest|MultiBP")
	void BP_UnpinMultiBPPinned();

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|MultiBP") int32 InBroadcastInt = 2026;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|MultiBP") FString InBroadcastMsg = TEXT("From_BP_Sender_跨蓝图广播");
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|MultiBP") FVector InBroadcastVec = FVector(10.0, 20.0, 30.0);
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|MultiBP") TArray<int32> InBroadcastArr;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|MultiBP") FString InPinnedMsg = TEXT("CrossBP_Pinned_Sticky_Payload");
};

/** 跨多蓝图独立监听端测试基类（由 BP_EventTest_MultiBP_ListenerA[FunctionName+链式转发] 与 BP_EventTest_MultiBP_ListenerB[Delegate] 分别实现） */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API UGESBPMultiListenerTestBase : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override
	{
		return HasAnyFlags(RF_ClassDefaultObject) ? nullptr : (GetOuter() ? GetOuter()->GetWorld() : nullptr);
	}

	/** 清空所有跨蓝图接收计数与输出快照 */
	void ResetOutputs();

	/** 注册本蓝图的监听节点 */
	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest|MultiBP")
	void BP_RegisterMultiBPListeners();

	/** 晚到注册 Pinned 事件监听，用于验证跨蓝图粘性立即送达 */
	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest|MultiBP")
	void BP_RegisterLatePinnedListener();

	/** 移除本蓝图全部监听 */
	UFUNCTION(BlueprintImplementableEvent, Category = "GESTest|MultiBP")
	void BP_RemoveAllListeners();

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|MultiBP") bool bEnableRelayOnReceive = false;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest|MultiBP") FString RelayPayloadPrefix = TEXT("RelayedBy_ListenerA");

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|MultiBP") int32 BroadcastCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|MultiBP") int32 OutInt = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|MultiBP") FString OutMsg;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|MultiBP") FVector OutVec = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|MultiBP") TArray<int32> OutArr;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|MultiBP") int32 RelayCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|MultiBP") FString OutRelayMsg;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|MultiBP") int32 OutRelaySeq = 0;

	UPROPERTY(BlueprintReadWrite, Category = "GESTest|MultiBP") int32 PinnedCount = 0;
	UPROPERTY(BlueprintReadWrite, Category = "GESTest|MultiBP") FString OutPinnedMsg;
};
