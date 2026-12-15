#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

class FGameEventManager;
class UGameEventTestReceiver;

DECLARE_LOG_CATEGORY_EXTERN(LogGameEventSystemTest, Log, All);

#define GAME_EVENT_TEST_CLASS(TestClass, PrettyName, TestFlags) \
IMPLEMENT_SIMPLE_AUTOMATION_TEST(TestClass, PrettyName, TestFlags)

#define BEGIN_GAME_EVENT_TEST(TestClassName) \
	bool TestClassName::RunTest(const FString& Parameters)

#define GAME_EVENT_TEST_TEXT(Condition, Message) \
	do { \
		const FString _MsgStr = TEXT(Message); \
		if (!(Condition)) { \
			UE_LOG(LogGameEventSystemTest, Error, TEXT("GAME_EVENT_TEST_TEXT: failed, msg=%s"), *_MsgStr); \
			TestTrue(_MsgStr, Condition); \
			return false; \
		} else if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose)) { \
			UE_LOG(LogGameEventSystemTest, Verbose, TEXT("GAME_EVENT_TEST_TEXT: passed, msg=%s"), *_MsgStr); \
		} \
	} while(0)

#define GAME_EVENT_TEST_STR(Condition, Message) \
	do { \
		const FString _MsgStr = (Message); \
		if (!(Condition)) { \
			UE_LOG(LogGameEventSystemTest, Error, TEXT("GAME_EVENT_TEST_STR: failed, msg=%s"), *_MsgStr); \
			TestFalse(_MsgStr, Condition); \
			return false; \
		} else if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose)) { \
			UE_LOG(LogGameEventSystemTest, Verbose, TEXT("GAME_EVENT_TEST_STR: passed, msg=%s"), *_MsgStr); \
		} \
	} while(0)

#define GAME_EVENT_TEST_EQUAL(Actual, Expected, Message, ...) \
	do { \
		if ((Actual) != (Expected)) { \
			UE_LOG(LogGameEventSystemTest, Error, TEXT("GAME_EVENT_TEST_EQUAL: failed, msg=") TEXT(Message), ##__VA_ARGS__); \
			TestEqual(TEXT(Message), Actual, Expected); \
			return false; \
		} else if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose)) { \
			UE_LOG(LogGameEventSystemTest, Verbose, TEXT("GAME_EVENT_TEST_EQUAL: passed, msg=") TEXT(Message), ##__VA_ARGS__); \
		} \
	} while(0)

#define GAME_EVENT_TEST_NOT_EQUAL(Actual, Expected, Message) \
	do { \
		if ((Actual) == (Expected)) { \
			UE_LOG(LogGameEventSystemTest, Error, TEXT("GAME_EVENT_TEST_NOT_EQUAL: failed, msg=%s"), TEXT(Message)); \
			TestNotEqual(TEXT(Message), Actual, Expected); \
			return false; \
		} else if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose)) { \
			UE_LOG(LogGameEventSystemTest, Verbose, TEXT("GAME_EVENT_TEST_NOT_EQUAL: passed, msg=%s"), TEXT(Message)); \
		} \
	} while(0)

#define GAME_EVENT_TEST_NULL(Pointer, Message) \
	do { \
		if ((Pointer) != nullptr) { \
			UE_LOG(LogGameEventSystemTest, Error, TEXT("GAME_EVENT_TEST_NULL: failed, msg=%s"), TEXT(Message)); \
			TestNull(TEXT(Message), Pointer); \
			return false; \
		} else if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose)) { \
			UE_LOG(LogGameEventSystemTest, Verbose, TEXT("GAME_EVENT_TEST_NULL: passed, msg=%s"), TEXT(Message)); \
		} \
	} while(0)

#define GAME_EVENT_TEST_NOT_NULL(Pointer, Format, ...) \
	do { \
		if ((Pointer) == nullptr) { \
			UE_LOG(LogGameEventSystemTest, Error, TEXT("GAME_EVENT_TEST_NOT_NULL: failed, msg=") TEXT(Format), ##__VA_ARGS__); \
			TestNotNull(TEXT(Format), Pointer); \
			return false; \
		} else if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose)) { \
			UE_LOG(LogGameEventSystemTest, Verbose, TEXT("GAME_EVENT_TEST_NOT_NULL: passed, msg=") TEXT(Format), ##__VA_ARGS__); \
		} \
	} while(0)

#define GAME_EVENT_TEST_PERFORMANCE(TestFunction, MaxTimeMs, Message) \
	do { \
		double ExecutionTime = FGameEventTestHelper::MeasureEventPerformance([&]() { TestFunction; }, 1); \
		if (ExecutionTime > MaxTimeMs) { \
			UE_LOG(LogGameEventSystemTest, Error, TEXT("GAME_EVENT_TEST_PERFORMANCE: failed, msg=%s elapsed_ms=%.3f max_ms=%.3f"), TEXT(Message), ExecutionTime, MaxTimeMs); \
			return false; \
		} else if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose)) { \
			UE_LOG(LogGameEventSystemTest, Verbose, TEXT("GAME_EVENT_TEST_PERFORMANCE: passed, msg=%s elapsed_ms=%.3f"), TEXT(Message), ExecutionTime); \
		} \
	} while(0)

#define GAME_EVENT_LOG_INFO(Format, ...) \
	UE_LOG(LogGameEventSystemTest, Log, TEXT(Format), ##__VA_ARGS__)

#define GAME_EVENT_LOG_WARNING(Format, ...) \
	UE_LOG(LogGameEventSystemTest, Warning, TEXT(Format), ##__VA_ARGS__)

#define GAME_EVENT_LOG_ERROR(Format, ...) \
	UE_LOG(LogGameEventSystemTest, Error, TEXT(Format), ##__VA_ARGS__)

#define GAME_EVENT_LOG_SUCCESS(Format, ...) \
	UE_LOG(LogGameEventSystemTest, Display, TEXT(Format), ##__VA_ARGS__)

#define GAME_EVENT_TEST_GROUP_START(GroupName) \
	UE_LOG(LogGameEventSystemTest, Display, TEXT("GAME_EVENT_TEST_GROUP_START: started, group=%s"), TEXT(GroupName)); \
	int32 GroupTestCount = 0; \
	int32 GroupPassedCount = 0;

#define GAME_EVENT_TEST_GROUP_END(GroupName) \
	UE_LOG(LogGameEventSystemTest, Display, TEXT("GAME_EVENT_TEST_GROUP_END: completed, group=%s total=%d passed=%d failed=%d pass_rate=%.1f%%"), \
		TEXT(GroupName), GroupTestCount, GroupPassedCount, GroupTestCount - GroupPassedCount, \
		GroupTestCount > 0 ? (float(GroupPassedCount) / float(GroupTestCount) * 100.0f) : 0.0f);

#define GAME_EVENT_GROUP_TEST_RESULT(bSuccess) \
	do { \
		GroupTestCount++; \
		if (bSuccess) { \
			GroupPassedCount++; \
		} \
	} while(0)

/** 自动化测试阈值与边界常量。 */
namespace GameEventTestConstants
{
	// 性能测试常量
	static const int32 DEFAULT_PERFORMANCE_ITERATIONS = 1000;
	static const double MAX_SINGLE_EVENT_TIME_MS = 1.0; // 单个事件最大执行时间1毫秒
	static const double MAX_BATCH_EVENT_TIME_MS = 100.0; // 批量事件最大执行时间100毫秒

	// 多线程测试常量
	static const int32 DEFAULT_THREAD_COUNT = 4;
	static const int32 DEFAULT_ITERATIONS_PER_THREAD = 25;
	static const int32 STRESS_TEST_ITERATIONS = 10000;
	static const float STRESS_TEST_MAX_TIME_SECONDS = 30.0f;

	// 等待时间常量
	static const float EVENT_PROCESSING_WAIT_TIME = 0.05f; // 50毫秒
	static const float MULTI_THREAD_WAIT_TIME = 1.0f; // 1秒

	// 测试数据常量
	static const int32 TEST_ARRAY_SIZE = 10;
	static const int32 TEST_MAP_SIZE = 5;
	static const int32 LARGE_CONTAINER_SIZE = 1000;

	// 边界值测试常量
	static const int8 TEST_INT8_MIN = -128;
	static const int8 TEST_INT8_MAX = 127;
	static const uint8 TEST_UINT8_MAX = 255;
	static const int16 TEST_INT16_MIN = -32768;
	static const int16 TEST_INT16_MAX = 32767;
	static const uint16 TEST_UINT16_MAX = 65535;
	static const int32 TEST_INT32_MIN = -2147483648;
	static const int32 TEST_INT32_MAX = 2147483647;
	static const uint32 TEST_UINT32_MAX = 4294967295U;
	static const int64 TEST_INT64_MIN = (-9223372036854775807LL - 1);
	static const int64 TEST_INT64_MAX = 9223372036854775807LL;
	static const uint64 TEST_UINT64_MAX = 18446744073709551615ULL;
	static const float TEST_FLOAT_MIN = -3.4028235e+38f;
	static const float TEST_FLOAT_MAX = 3.4028235e+38f;
	static const double TEST_DOUBLE_MIN = -1.7976931348623158e+308;
	static const double TEST_DOUBLE_MAX = 1.7976931348623158e+308;
}

/**
 * 测试事件ID常量
 */
namespace GameEventTestEvents
{
	// 基础类型事件ID
	static const FString BOOL_EVENT = TEXT("Test.Bool");
	static const FString INT8_EVENT = TEXT("Test.Int8");
	static const FString UINT8_EVENT = TEXT("Test.UInt8");
	static const FString INT16_EVENT = TEXT("Test.Int16");
	static const FString UINT16_EVENT = TEXT("Test.UInt16");
	static const FString INT32_EVENT = TEXT("Test.Int32");
	static const FString UINT32_EVENT = TEXT("Test.UInt32");
	static const FString INT64_EVENT = TEXT("Test.Int64");
	static const FString UINT64_EVENT = TEXT("Test.UInt64");
	static const FString FLOAT_EVENT = TEXT("Test.Float");
	static const FString DOUBLE_EVENT = TEXT("Test.Double");

	// 字符串类型事件ID
	static const FString STRING_EVENT = TEXT("Test.String");
	static const FString NAME_EVENT = TEXT("Test.Name");
	static const FString TEXT_EVENT = TEXT("Test.Text");

	// 数学类型事件ID
	static const FString VECTOR_EVENT = TEXT("Test.Vector");
	static const FString VECTOR2D_EVENT = TEXT("Test.Vector2D");
	static const FString VECTOR4_EVENT = TEXT("Test.Vector4");
	static const FString ROTATOR_EVENT = TEXT("Test.Rotator");
	static const FString QUAT_EVENT = TEXT("Test.Quat");
	static const FString TRANSFORM_EVENT = TEXT("Test.Transform");
	static const FString COLOR_EVENT = TEXT("Test.Color");
	static const FString LINEAR_COLOR_EVENT = TEXT("Test.LinearColor");

	// 自定义类型事件ID
	static const FString ENUM_EVENT = TEXT("Test.Enum");
	static const FString ENUM64_EVENT = TEXT("Test.Enum64");
	static const FString PRIORITY_EVENT = TEXT("Test.Priority");
	static const FString STATE_EVENT = TEXT("Test.State");
	static const FString SIMPLE_STRUCT_EVENT = TEXT("Test.SimpleStruct");
	static const FString COMPLEX_STRUCT_EVENT = TEXT("Test.ComplexStruct");
	static const FString NESTED_STRUCT_EVENT = TEXT("Test.NestedStruct");

	// 容器类型事件ID
	static const FString INT_ARRAY_EVENT = TEXT("Test.IntArray");
	static const FString STRING_ARRAY_EVENT = TEXT("Test.StringArray");
	static const FString INT_SET_EVENT = TEXT("Test.IntSet");
	static const FString STRING_TO_INT_MAP_EVENT = TEXT("Test.StringToIntMap");
	static const FString INT_TO_FLOAT_MAP_EVENT = TEXT("Test.IntToFloatMap");

	// 嵌套容器类型事件ID
	static const FString NESTED_INT_ARRAY_EVENT = TEXT("Test.NestedIntArray");
	static const FString STRING_TO_FLOAT_ARRAY_MAP_EVENT = TEXT("Test.StringToFloatArrayMap");
	static const FString STRUCT_ARRAY_EVENT = TEXT("Test.StructArray");

	// 多参数事件ID
	static const FString MULTI_PARAM_EVENT = TEXT("Test.MultiParam");
	static const FString COMPLEX_MULTI_PARAM_EVENT = TEXT("Test.ComplexMultiParam");

	// 无参数事件ID
	static const FString SIMPLE_EVENT = TEXT("Test.Simple");

	// 边界情况事件ID
	static const FString BOUNDARY_ENUM_EVENT = TEXT("Test.BoundaryEnum");
	static const FString NON_BLUEPRINT_ENUM_EVENT = TEXT("Test.NonBlueprintEnum");

	// Lambda测试事件ID
	static const FString LAMBDA_INT_EVENT = TEXT("Test.Lambda.Int");
	static const FString LAMBDA_STRING_EVENT = TEXT("Test.Lambda.String");
	static const FString LAMBDA_MULTI_PARAM_EVENT = TEXT("Test.Lambda.MultiParam");

	// 多线程测试事件ID
	static const FString MULTITHREAD_EVENT = TEXT("Test.MultiThread");
	static const FString STRESS_TEST_EVENT = TEXT("Test.StressTest");

	// 错误处理测试事件ID
	static const FString ERROR_HANDLING_EVENT = TEXT("Test.ErrorHandling");
	static const FString INVALID_EVENT = TEXT("");
	static const FString NULL_RECEIVER_EVENT = TEXT("Test.NullReceiver");
}

/**
 * 测试统计信息结构
 */
struct FGameEventTestStatistics
{
	int32 TotalTests = 0;
	int32 PassedTests = 0;
	int32 FailedTests = 0;
	double TotalExecutionTime = 0.0;
	double AverageExecutionTime = 0.0;
	double MinExecutionTime = DBL_MAX;
	double MaxExecutionTime = 0.0;

	void Reset()
	{
		TotalTests = 0;
		PassedTests = 0;
		FailedTests = 0;
		TotalExecutionTime = 0.0;
		AverageExecutionTime = 0.0;
		MinExecutionTime = DBL_MAX;
		MaxExecutionTime = 0.0;
	}

	void AddTestResult(bool bPassed, double ExecutionTime)
	{
		TotalTests++;
		if (bPassed)
		{
			PassedTests++;
		}
		else
		{
			FailedTests++;
		}

		TotalExecutionTime += ExecutionTime;
		AverageExecutionTime = TotalExecutionTime / TotalTests;

		if (ExecutionTime < MinExecutionTime)
		{
			MinExecutionTime = ExecutionTime;
		}

		if (ExecutionTime > MaxExecutionTime)
		{
			MaxExecutionTime = ExecutionTime;
		}
	}

	float GetSuccessRate() const
	{
		return TotalTests > 0 ? (float(PassedTests) / float(TotalTests) * 100.0f) : 0.0f;
	}

	FString ToString() const
	{
		return FString::Printf(TEXT("总测试数:%d, 通过:%d, 失败:%d, 成功率:%.1f%%, 总时间:%.3fms, 平均时间:%.3fms, 最快:%.3fms, 最慢:%.3fms"),
		                       TotalTests,
		                       PassedTests,
		                       FailedTests,
		                       GetSuccessRate(),
		                       TotalExecutionTime,
		                       AverageExecutionTime,
		                       MinExecutionTime,
		                       MaxExecutionTime);
	}
};

/** 自动化测试辅助工具集合。 */
class GAMEEVENTSYSTEMTEST_API FAdvancedGameEventTestHelper
{
public:
	static FGameEventTestStatistics CreateTestStatistics();

	template<typename T>
	static bool AreArraysEqual(const TArray<T>& A, const TArray<T>& B);

	template<typename T>
	static bool AreSetsEqual(const TSet<T>& A, const TSet<T>& B);

	template<typename K, typename V>
	static bool AreMapsEqual(const TMap<K, V>& A, const TMap<K, V>& B);

	static bool AreNestedArraysEqual(const TArray<TArray<int32>>& A, const TArray<TArray<int32>>& B);

	static bool AreFloatsEqual(float A, float B, float Tolerance = 0.0001f);
	static bool AreDoublesEqual(double A, double B, double Tolerance = 0.000001);

	static bool AreVectorsEqual(const FVector& A, const FVector& B, float Tolerance = 0.0001f);
	static bool AreVector2DsEqual(const FVector2D& A, const FVector2D& B, float Tolerance = 0.0001f);
	static bool AreVector4sEqual(const FVector4& A, const FVector4& B, float Tolerance = 0.0001f);

	static bool AreRotatorsEqual(const FRotator& A, const FRotator& B, float Tolerance = 0.0001f);
	static bool AreQuatsEqual(const FQuat& A, const FQuat& B, float Tolerance = 0.0001f);

	static bool AreTransformsEqual(const FTransform& A, const FTransform& B, float Tolerance = 0.0001f);

	static bool AreColorsEqual(const FColor& A, const FColor& B);
	static bool AreLinearColorsEqual(const FLinearColor& A, const FLinearColor& B, float Tolerance = 0.0001f);

	static FVector GenerateRandomVector();
	static FRotator GenerateRandomRotator();
	static FColor GenerateRandomColor();
	static FLinearColor GenerateRandomLinearColor();
	static FTransform GenerateRandomTransform();

	static TArray<int32> GetBoundaryIntegers();
	static TArray<float> GetBoundaryFloats();
	static TArray<double> GetBoundaryDoubles();

	static bool RunConcurrentStressTest(TFunction<void()> TestFunction, int32 ConcurrentThreads, int32 IterationsPerThread);

	static void CheckMemoryLeaks(TFunction<void()> TestFunction);
};

template<typename T>
bool FAdvancedGameEventTestHelper::AreArraysEqual(const TArray<T>& A, const TArray<T>& B)
{
	if (A.Num() != B.Num())
	{
		return false;
	}

	for (int32 i = 0; i < A.Num(); ++i)
	{
		if (A[i] != B[i])
		{
			return false;
		}
	}

	return true;
}

template<typename T>
bool FAdvancedGameEventTestHelper::AreSetsEqual(const TSet<T>& A, const TSet<T>& B)
{
	if (A.Num() != B.Num())
	{
		return false;
	}

	for (const T& Element : A)
	{
		if (!B.Contains(Element))
		{
			return false;
		}
	}

	return true;
}

template<typename K, typename V>
bool FAdvancedGameEventTestHelper::AreMapsEqual(const TMap<K, V>& A, const TMap<K, V>& B)
{
	if (A.Num() != B.Num())
	{
		return false;
	}

	for (const auto& Pair : A)
	{
		const V* ValueB = B.Find(Pair.Key);
		if (!ValueB || *ValueB != Pair.Value)
		{
			return false;
		}
	}

	return true;
}
