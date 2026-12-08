#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"
#include "GameEventTypes.h"
#include <atomic>
#include "GameEventTestTypes.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogGESRuntimeTest, Log, All);

// 原生 GameplayTag 声明，确保编辑器与打包版本均无需额外配置即可解析标签
UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_GESTest_Cpp_TagEvent);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_GESTest_BP_FuncTag);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_GESTest_BP_DelegateTag);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_GESTest_BP_PinnedTag);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_GESTest_Cross_CppToBP_Tag);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_GESTest_Cross_BPToCpp_Tag);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_GESTest_Payload_Alpha);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_GESTest_Payload_Beta);

/** 单个测试用例的执行结果快照，供 UMG 界面与日志报告展示 */
USTRUCT(BlueprintType)
struct GAMEEVENTSHOWCASE_API FGESTestCaseResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "GESTest")
	FString Category;

	UPROPERTY(BlueprintReadOnly, Category = "GESTest")
	FString Name;

	UPROPERTY(BlueprintReadOnly, Category = "GESTest")
	bool bPassed = false;

	UPROPERTY(BlueprintReadOnly, Category = "GESTest")
	FString Detail;

	UPROPERTY(BlueprintReadOnly, Category = "GESTest")
	double DurationMs = 0.0;
};

/** 常规蓝图 8 位枚举 */
UENUM(BlueprintType)
enum class EGESTestEnum : uint8
{
	None    = 0 UMETA(DisplayName = "None"),
	Alpha   = 1 UMETA(DisplayName = "Alpha"),
	Beta    = 2 UMETA(DisplayName = "Beta"),
	Gamma   = 3 UMETA(DisplayName = "Gamma"),
	Delta   = 4 UMETA(DisplayName = "Delta"),
	Epsilon = 5 UMETA(DisplayName = "Epsilon")
};

/** 独立枚举类型，用于验证不同枚举间的类型不兼容校验 */
UENUM(BlueprintType)
enum class EGESOtherEnum : uint8
{
	Zero = 0,
	One  = 1,
	Two  = 2
};

/** 传统命名空间式字节枚举，用于覆盖 TEnumAsByte 属性路径 */
UENUM(BlueprintType)
namespace EGESLegacyEnum
{
	enum Type : int
	{
		First  = 0,
		Second = 1,
		Third  = 2
	};
}

/** 极值 8 位枚举 */
UENUM()
enum class EGESBoundaryEnum : uint8
{
	MinValue = 0,
	MidValue = 127,
	MaxValue = 255
};

/** 非蓝图 8 位枚举 */
UENUM()
enum class EGESNonBPEnum8 : uint8
{
	V0 = 0,
	V1 = 1,
	V2 = 233
};

/** 非蓝图 16 位枚举 */
UENUM()
enum class EGESNonBPEnum16 : uint16
{
	V0 = 0,
	V1 = 1,
	V2 = 34444
};

/** 非蓝图 32 位枚举 */
UENUM()
enum class EGESNonBPEnum32 : uint32
{
	V0 = 0,
	V1 = 1,
	V2 = 2333444
};

/** 非蓝图 64 位枚举 */
UENUM()
enum class EGESNonBPEnum64 : uint64
{
	V0 = 0,
	V1 = 1,
	V2 = 45554444ULL
};

/** 简单结构体，包含基础整数、字符串与布尔字段 */
USTRUCT(BlueprintType)
struct GAMEEVENTSHOWCASE_API FGESSimpleStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	int32 IntValue = 0;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	FString StringValue;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	bool bBoolValue = false;

	/** 默认构造 */
	FGESSimpleStruct() = default;

	/** 按字段值构造简单结构体 */
	FGESSimpleStruct(int32 InInt, const FString& InStr, bool InBool)
		: IntValue(InInt)
		, StringValue(InStr)
		, bBoolValue(InBool)
	{
	}

	/** 比较结构体所有字段是否相等 */
	bool operator==(const FGESSimpleStruct& Other) const
	{
		return IntValue == Other.IntValue &&
		       StringValue == Other.StringValue &&
		       bBoolValue == Other.bBoolValue;
	}

	/** 比较结构体是否不等 */
	bool operator!=(const FGESSimpleStruct& Other) const
	{
		return !(*this == Other);
	}
};

/** 另一独立结构体，用于验证结构体不匹配时正确拒绝 */
USTRUCT(BlueprintType)
struct GAMEEVENTSHOWCASE_API FGESOtherStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	int32 Code = 0;
};

/** 复杂结构体，涵盖枚举、向量、旋转、颜色、数组与映射表 */
USTRUCT(BlueprintType)
struct GAMEEVENTSHOWCASE_API FGESComplexStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	int32 Id = 0;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	FString Name;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	EGESTestEnum EnumVal = EGESTestEnum::None;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	FVector Position = FVector::ZeroVector;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	FRotator Rotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	FLinearColor Color = FLinearColor::Black;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	TArray<int32> IntList;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	TMap<FString, float> ScoreMap;

	/** 比较复杂结构体字段（浮点与数学类型带容差） */
	bool operator==(const FGESComplexStruct& Other) const
	{
		if (Id != Other.Id || Name != Other.Name || EnumVal != Other.EnumVal)
		{
			return false;
		}
		if (!Position.Equals(Other.Position, 0.001) || !Rotation.Equals(Other.Rotation, 0.001) || !Color.Equals(Other.Color, 0.001f))
		{
			return false;
		}
		if (IntList != Other.IntList || ScoreMap.Num() != Other.ScoreMap.Num())
		{
			return false;
		}
		for (const TPair<FString, float>& Pair : ScoreMap)
		{
			const float* OtherVal = Other.ScoreMap.Find(Pair.Key);
			if (!OtherVal || !FMath::IsNearlyEqual(*OtherVal, Pair.Value, 0.001f))
			{
				return false;
			}
		}
		return true;
	}

	/** 比较是否不等 */
	bool operator!=(const FGESComplexStruct& Other) const
	{
		return !(*this == Other);
	}
};

/** 嵌套结构体，包含子结构体、复杂结构体、结构体数组与 GameplayTag */
USTRUCT(BlueprintType)
struct GAMEEVENTSHOWCASE_API FGESNestedStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	FGESSimpleStruct SimpleItem;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	FGESComplexStruct ComplexItem;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	TArray<FGESSimpleStruct> StructArray;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	FGameplayTag Tag;

	/** 比较嵌套结构体所有反射成员是否相等 */
	bool operator==(const FGESNestedStruct& Other) const
	{
		return SimpleItem == Other.SimpleItem &&
		       ComplexItem == Other.ComplexItem &&
		       StructArray == Other.StructArray &&
		       Tag == Other.Tag;
	}
};

class UGESTestObject;

/** 持有 UObject 强引用的结构体，用于验证 Pinned 事件的 GC 存活保活与卸载释放 */
USTRUCT(BlueprintType)
struct GAMEEVENTSHOWCASE_API FGESObjectHolderStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	TObjectPtr<UGESTestObject> HeldObject = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	TArray<TObjectPtr<UGESTestObject>> HeldArray;
};

/** 测试用 UObject 基类，用于对象传输、多态、软引用与 GC 存活测试 */
UCLASS(BlueprintType)
class GAMEEVENTSHOWCASE_API UGESTestObject : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	int32 ObjectId = 0;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	FString ObjectName = TEXT("DefaultTestObject");
};

/** UGESTestObject 子类，用于验证子类对象向父类监听器的多态传递 */
UCLASS(BlueprintType)
class GAMEEVENTSHOWCASE_API UGESChildTestObject : public UGESTestObject
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	FString ChildLabel = TEXT("Child");

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	float ChildScore = 0.0f;
};

/** 与 UGESTestObject 无继承关系的类，用于验证不兼容对象拒绝 */
UCLASS(BlueprintType)
class GAMEEVENTSHOWCASE_API UGESUnrelatedTestObject : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESTest")
	int32 Marker = 0;
};

/** C++ 侧综合测试接收器，提供全部基础类型、结构体、枚举、对象、容器、多参数及委托回调 */
UCLASS(BlueprintType)
class GAMEEVENTSHOWCASE_API UGESCppTestReceiver : public UObject
{
	GENERATED_BODY()

public:
	/** 重置全部接收计数与缓存结果 */
	void ResetState();

	int32 ReceivedCount = 0;
	int32 SecondCallbackCount = 0;
	std::atomic<int32> AtomicCount{ 0 };

	// 基础类型回调
	UFUNCTION() void OnBool(bool bVal);
	UFUNCTION() void OnInt8(int8 Val);
	UFUNCTION() void OnUInt8(uint8 Val);
	UFUNCTION() void OnInt16(int16 Val);
	UFUNCTION() void OnUInt16(uint16 Val);
	UFUNCTION() void OnInt32(int32 Val);
	UFUNCTION() void OnUInt32(uint32 Val);
	UFUNCTION() void OnInt64(int64 Val);
	UFUNCTION() void OnUInt64(uint64 Val);
	UFUNCTION() void OnFloat(float Val);
	UFUNCTION() void OnDouble(double Val);

	// 字符串与标签回调
	UFUNCTION() void OnString(const FString& Val);
	UFUNCTION() void OnName(const FName& Val);
	UFUNCTION() void OnText(const FText& Val);
	UFUNCTION() void OnGameplayTag(const FGameplayTag& Val);

	// 数学与引擎基础结构体回调
	UFUNCTION() void OnVector(const FVector& Val);
	UFUNCTION() void OnVector2D(const FVector2D& Val);
	UFUNCTION() void OnVector4(const FVector4& Val);
	UFUNCTION() void OnRotator(const FRotator& Val);
	UFUNCTION() void OnQuat(const FQuat& Val);
	UFUNCTION() void OnTransform(const FTransform& Val);
	UFUNCTION() void OnColor(const FColor& Val);
	UFUNCTION() void OnLinearColor(const FLinearColor& Val);
	UFUNCTION() void OnGuid(const FGuid& Val);

	// 枚举回调
	UFUNCTION() void OnTestEnum(EGESTestEnum Val);
	UFUNCTION() void OnOtherEnum(EGESOtherEnum Val);
	UFUNCTION() void OnLegacyEnum(TEnumAsByte<EGESLegacyEnum::Type> Val);
	UFUNCTION() void OnBoundaryEnum(EGESBoundaryEnum Val);
	UFUNCTION() void OnNonBPEnum8(EGESNonBPEnum8 Val);
	UFUNCTION() void OnNonBPEnum16(EGESNonBPEnum16 Val);
	UFUNCTION() void OnNonBPEnum32(EGESNonBPEnum32 Val);
	UFUNCTION() void OnNonBPEnum64(EGESNonBPEnum64 Val);

	// 结构体与对象/类/软引用回调
	UFUNCTION() void OnSimpleStruct(const FGESSimpleStruct& Val);
	UFUNCTION() void OnOtherStruct(const FGESOtherStruct& Val);
	UFUNCTION() void OnComplexStruct(const FGESComplexStruct& Val);
	UFUNCTION() void OnNestedStruct(const FGESNestedStruct& Val);
	UFUNCTION() void OnObjectHolderStruct(const FGESObjectHolderStruct& Val);
	UFUNCTION() void OnUObject(UObject* Val);
	UFUNCTION() void OnTestObject(UGESTestObject* Val);
	UFUNCTION() void OnChildObject(UGESChildTestObject* Val);
	UFUNCTION() void OnClass(UClass* Val);
	UFUNCTION() void OnSoftObject(TSoftObjectPtr<UObject> Val);
	UFUNCTION() void OnSoftClass(TSoftClassPtr<UObject> Val);

	// 容器回调
	UFUNCTION() void OnIntArray(const TArray<int32>& Val);
	UFUNCTION() void OnStringArray(const TArray<FString>& Val);
	UFUNCTION() void OnStructArray(const TArray<FGESSimpleStruct>& Val);
	UFUNCTION() void OnObjectArray(const TArray<UGESTestObject*>& Val);
	UFUNCTION() void OnEnumArray(const TArray<EGESTestEnum>& Val);
	UFUNCTION() void OnIntSet(const TSet<int32>& Val);
	UFUNCTION() void OnStringSet(const TSet<FString>& Val);
	UFUNCTION() void OnStringIntMap(const TMap<FString, int32>& Val);
	UFUNCTION() void OnIntFloatMap(const TMap<int32, float>& Val);
	UFUNCTION() void OnStringStructMap(const TMap<FString, FGESSimpleStruct>& Val);
	UFUNCTION() void OnIntObjectMap(const TMap<int32, UGESTestObject*>& Val);

	// 多参数（0~8 参数）及特殊修饰符回调
	UFUNCTION() void OnNoParam();
	UFUNCTION() void OnNoParamSecond();
	UFUNCTION() void OnTwoParam(int32 A, const FString& B);
	UFUNCTION() void OnThreeParam(int32 A, const FString& B, bool bC);
	UFUNCTION() void OnFourParam(bool P0, int32 P1, float P2, const FString& P3);
	UFUNCTION() void OnFiveParam(bool P0, int32 P1, float P2, const FString& P3, const FName& P4);
	UFUNCTION() void OnSixParam(bool P0, int32 P1, float P2, const FString& P3, const FName& P4, const FVector& P5);
	UFUNCTION() void OnSevenParam(bool P0, int32 P1, float P2, const FString& P3, const FName& P4, const FVector& P5, EGESTestEnum P6);
	UFUNCTION() void OnEightParam(bool P0, int32 P1, int64 P2, double P3, const FString& P4, const FName& P5, const FVector& P6, const FGESSimpleStruct& P7);
	UFUNCTION() int32 OnReturnAndOutParam(int32 InValue, int32& OutValue);
	UFUNCTION() void OnRefParam(UPARAM(ref) int32& RefValue);

	// FEventPropertyDelegate 回调
	UFUNCTION() void OnPropertyDelegate(const TArray<FPropertyContext>& Properties);

	// 最后接收值记录
	bool LastBool = false;
	int8 LastInt8 = 0;
	uint8 LastUInt8 = 0;
	int16 LastInt16 = 0;
	uint16 LastUInt16 = 0;
	int32 LastInt32 = 0;
	uint32 LastUInt32 = 0;
	int64 LastInt64 = 0;
	uint64 LastUInt64 = 0;
	float LastFloat = 0.0f;
	double LastDouble = 0.0;

	FString LastString;
	FName LastName = NAME_None;
	FText LastText;
	FGameplayTag LastGameplayTag;

	FVector LastVector = FVector::ZeroVector;
	FVector2D LastVector2D = FVector2D::ZeroVector;
	FVector4 LastVector4 = FVector4::Zero();
	FRotator LastRotator = FRotator::ZeroRotator;
	FQuat LastQuat = FQuat::Identity;
	FTransform LastTransform = FTransform::Identity;
	FColor LastColor = FColor::Black;
	FLinearColor LastLinearColor = FLinearColor::Black;
	FGuid LastGuid;

	EGESTestEnum LastTestEnum = EGESTestEnum::None;
	EGESOtherEnum LastOtherEnum = EGESOtherEnum::Zero;
	TEnumAsByte<EGESLegacyEnum::Type> LastLegacyEnum = EGESLegacyEnum::First;
	EGESBoundaryEnum LastBoundaryEnum = EGESBoundaryEnum::MinValue;
	EGESNonBPEnum8 LastNonBPEnum8 = EGESNonBPEnum8::V0;
	EGESNonBPEnum16 LastNonBPEnum16 = EGESNonBPEnum16::V0;
	EGESNonBPEnum32 LastNonBPEnum32 = EGESNonBPEnum32::V0;
	EGESNonBPEnum64 LastNonBPEnum64 = EGESNonBPEnum64::V0;

	FGESSimpleStruct LastSimpleStruct;
	FGESOtherStruct LastOtherStruct;
	FGESComplexStruct LastComplexStruct;
	FGESNestedStruct LastNestedStruct;
	FGESObjectHolderStruct LastObjectHolderStruct;

	TWeakObjectPtr<UObject> LastUObject;
	bool bLastUObjectWasNull = false;
	TWeakObjectPtr<UGESTestObject> LastTestObject;
	bool bLastTestObjectWasNull = false;
	TWeakObjectPtr<UGESChildTestObject> LastChildObject;
	UClass* LastClass = nullptr;
	TSoftObjectPtr<UObject> LastSoftObject;
	TSoftClassPtr<UObject> LastSoftClass;

	TArray<int32> LastIntArray;
	TArray<FString> LastStringArray;
	TArray<FGESSimpleStruct> LastStructArray;
	TArray<TWeakObjectPtr<UGESTestObject>> LastObjectArray;
	TArray<EGESTestEnum> LastEnumArray;
	TSet<int32> LastIntSet;
	TSet<FString> LastStringSet;
	TMap<FString, int32> LastStringIntMap;
	TMap<int32, float> LastIntFloatMap;
	TMap<FString, FGESSimpleStruct> LastStringStructMap;
	TMap<int32, TWeakObjectPtr<UGESTestObject>> LastIntObjectMap;

	int32 LastDelegateParamCount = -1;
	int32 LastDelegateFirstInt = 0;
	FString LastDelegateSecondString;
};
