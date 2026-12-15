#include "GameEventTestObjects.h"
#include "GameEventSystemTests.h"
#include "GameEventManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Async/Async.h"
#include "HAL/ThreadManager.h"

UGameEventTestReceiver::UGameEventTestReceiver()
{
	ResetTestState();
}

void UGameEventTestReceiver::ResetTestState()
{
	EventReceivedCount = 0;
	AtomicEventCount.store(0);
	
	LastReceivedString = TEXT("");
	LastReceivedInt = 0;
	LastReceivedFloat = 0.0f;
	
	LastBoolValue = false;
	LastInt8Value = 0;
	LastUInt8Value = 0;
	LastInt16Value = 0;
	LastUInt16Value = 0;
	LastInt64Value = 0;
	LastUInt64Value = 0;
	LastDoubleValue = 0.0;
	
	LastNameValue = NAME_None;
	LastTextValue = FText::GetEmpty();
	
	LastVectorValue = FVector::ZeroVector;
	LastVector2DValue = FVector2D::ZeroVector;
	LastVector4Value = FVector4::Zero();
	LastRotatorValue = FRotator::ZeroRotator;
	LastQuatValue = FQuat::Identity;
	LastTransformValue = FTransform::Identity;
	LastColorValue = FColor::White;
	LastLinearColorValue = FLinearColor::White;
	
	LastEnumValue = ETestEnum::None;
	LastPriorityValue = EGameEventPriority::Normal;
	LastStateValue = EGameEventState::Inactive;
	
	LastSimpleStructValue = FSimpleTestStruct();
	LastComplexStructValue = FComplexTestStruct();
	LastNestedStructValue = FNestedContainerStruct();
	
	LastIntArrayValue.Empty();
	LastStringArrayValue.Empty();
	LastIntSetValue.Empty();
	LastStringToIntMapValue.Empty();
	LastIntToFloatMapValue.Empty();
	
	LastNestedIntArrayValue.Empty();
	LastStringToFloatArrayMapValue.Empty();
	LastStructArrayValue.Empty();
	
	LastMultiParamValues = FMultiParamValues();
	LastComplexMultiParamValues = FComplexMultiParamValues();
	
	LastBoundaryEnumValue = EBoundaryEnum::MinValue;
	LastNonBlueprintEnumValue = ENonBlueprintEnum::Option1;
}

void UGameEventTestReceiver::OnBoolEvent(bool bValue)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastBoolValue = bValue;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnBoolEvent: received, value=%s"), bValue ? TEXT("true") : TEXT("false"));
	}
}

void UGameEventTestReceiver::OnInt8Event(int8 Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastInt8Value = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnInt8Event: received, value=%d"), Value);
	}
}

void UGameEventTestReceiver::OnUInt8Event(uint8 Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastUInt8Value = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnUInt8Event: received, value=%u"), Value);
	}
}

void UGameEventTestReceiver::OnInt16Event(int16 Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastInt16Value = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnInt16Event: received, value=%d"), Value);
	}
}

void UGameEventTestReceiver::OnUInt16Event(uint16 Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastUInt16Value = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnUInt16Event: received, value=%u"), Value);
	}
}

void UGameEventTestReceiver::OnInt32Event(int32 Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastReceivedInt = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnInt32Event: received, value=%d"), Value);
	}
}

void UGameEventTestReceiver::OnUInt32Event(uint32 Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnUInt32Event: received, value=%u"), Value);
	}
}

void UGameEventTestReceiver::OnInt64Event(int64 Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastInt64Value = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnInt64Event: received, value=%lld"), Value);
	}
}

void UGameEventTestReceiver::OnUInt64Event(uint64 Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastUInt64Value = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnUInt64Event: received, value=%llu"), Value);
	}
}

void UGameEventTestReceiver::OnFloatEvent(float Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastReceivedFloat = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnFloatEvent: received, value=%f"), Value);
	}
}

void UGameEventTestReceiver::OnDoubleEvent(double Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastDoubleValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnDoubleEvent: received, value=%lf"), Value);
	}
}

void UGameEventTestReceiver::OnStringEvent(const FString& Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastReceivedString = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnStringEvent: received, value=%s"), *Value);
	}
}

void UGameEventTestReceiver::OnNameEvent(const FName& Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastNameValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnNameEvent: received, value=%s"), *Value.ToString());
	}
}

void UGameEventTestReceiver::OnTextEvent(const FText& Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastTextValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnTextEvent: received, value=%s"), *Value.ToString());
	}
}

void UGameEventTestReceiver::OnVectorEvent(const FVector& Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastVectorValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnVectorEvent: received, value=%s"), *Value.ToString());
	}
}

void UGameEventTestReceiver::OnVector2DEvent(const FVector2D& Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastVector2DValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnVector2DEvent: received, value=%s"), *Value.ToString());
	}
}

void UGameEventTestReceiver::OnVector4Event(const FVector4& Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastVector4Value = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnVector4Event: received, value=%s"), *Value.ToString());
	}
}

void UGameEventTestReceiver::OnRotatorEvent(const FRotator& Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastRotatorValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnRotatorEvent: received, value=%s"), *Value.ToString());
	}
}

void UGameEventTestReceiver::OnQuatEvent(const FQuat& Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastQuatValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnQuatEvent: received, value=%s"), *Value.ToString());
	}
}

void UGameEventTestReceiver::OnTransformEvent(const FTransform& Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastTransformValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnTransformEvent: received, location=%s"), *Value.GetLocation().ToString());
	}
}

void UGameEventTestReceiver::OnColorEvent(const FColor& Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastColorValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnColorEvent: received, r=%d g=%d b=%d a=%d"), Value.R, Value.G, Value.B, Value.A);
	}
}

void UGameEventTestReceiver::OnLinearColorEvent(const FLinearColor& Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastLinearColorValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnLinearColorEvent: received, r=%.3f g=%.3f b=%.3f a=%.3f"), Value.R, Value.G, Value.B, Value.A);
	}
}

void UGameEventTestReceiver::OnEnumEvent(ETestEnum Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastEnumValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnEnumEvent: received, value=%d"), static_cast<int32>(Value));
	}
}

void UGameEventTestReceiver::OnPriorityEvent(EGameEventPriority Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastPriorityValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnPriorityEvent: received, value=%d"), static_cast<int32>(Value));
	}
}

void UGameEventTestReceiver::OnStateEvent(EGameEventState Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastStateValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnStateEvent: received, value=%d"), static_cast<int32>(Value));
	}
}

void UGameEventTestReceiver::OnNonBlueprintEnum64(ENonBlueprintEnum64 Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastEnum64Value = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnNonBlueprintEnum64: received, value=%llu"), static_cast<uint64>(LastEnum64Value));
	}
}

void UGameEventTestReceiver::OnSimpleStructEvent(const FSimpleTestStruct& Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastSimpleStructValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnSimpleStructEvent: received, value=%s"), *Value.ToString());
	}
}

void UGameEventTestReceiver::OnComplexStructEvent(const FComplexTestStruct& Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastComplexStructValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnComplexStructEvent: received, value=%s"), *Value.ToString());
	}
}

void UGameEventTestReceiver::OnNestedStructEvent(const FNestedContainerStruct& Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastNestedStructValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnNestedStructEvent: received, value=%s"), *Value.ToString());
	}
}

void UGameEventTestReceiver::OnIntArrayEvent(const TArray<int32>& Values)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastIntArrayValue = Values;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnIntArrayEvent: received, count=%d"), Values.Num());
	}
}

void UGameEventTestReceiver::OnStringArrayEvent(const TArray<FString>& Values)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastStringArrayValue = Values;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnStringArrayEvent: received, count=%d"), Values.Num());
	}
}

void UGameEventTestReceiver::OnIntSetEvent(const TSet<int32>& Values)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastIntSetValue = Values;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnIntSetEvent: received, count=%d"), Values.Num());
	}
}

void UGameEventTestReceiver::OnStringToIntMapEvent(const TMap<FString, int32>& Values)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastStringToIntMapValue = Values;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnStringToIntMapEvent: received, count=%d"), Values.Num());
	}
}

void UGameEventTestReceiver::OnIntToFloatMapEvent(const TMap<int32, float>& Values)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastIntToFloatMapValue = Values;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnIntToFloatMapEvent: received, count=%d"), Values.Num());
	}
}

void UGameEventTestReceiver::OnNestedIntArrayEvent(const TArray<TArray<int32>>& Values)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastNestedIntArrayValue = Values;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnNestedIntArrayEvent: received, outer_count=%d"), Values.Num());
	}
}

void UGameEventTestReceiver::OnStringToFloatArrayMapEvent(const TMap<FString, TArray<float>>& Values)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastStringToFloatArrayMapValue = Values;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnStringToFloatArrayMapEvent: received, count=%d"), Values.Num());
	}
}

void UGameEventTestReceiver::OnStructArrayEvent(const TArray<FSimpleTestStruct>& Values)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastStructArrayValue = Values;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnStructArrayEvent: received, count=%d"), Values.Num());
	}
}

void UGameEventTestReceiver::OnMultiParamEvent(int32 IntValue, const FString& StringValue, bool bBoolValue)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastMultiParamValues.IntValue = IntValue;
	LastMultiParamValues.StringValue = StringValue;
	LastMultiParamValues.bBoolValue = bBoolValue;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnMultiParamEvent: received, int=%d str=%s bool=%s"),
		       IntValue, *StringValue, bBoolValue ? TEXT("true") : TEXT("false"));
	}
}

void UGameEventTestReceiver::OnComplexMultiParamEvent(const FVector& Position, EGameEventPriority Priority, const TArray<int32>& Values)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastComplexMultiParamValues.Position = Position;
	LastComplexMultiParamValues.Priority = Priority;
	LastComplexMultiParamValues.Values = Values;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnComplexMultiParamEvent: received, pos=%s priority=%d count=%d"),
		       *Position.ToString(), static_cast<int32>(Priority), Values.Num());
	}
}

void UGameEventTestReceiver::OnSimpleEvent()
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnSimpleEvent: received"));
	}
}

void UGameEventTestReceiver::OnBoundaryEnumEvent(EBoundaryEnum Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastBoundaryEnumValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnBoundaryEnumEvent: received, value=%d"), static_cast<int32>(Value));
	}
}

void UGameEventTestReceiver::OnNonBlueprintEnumEvent(ENonBlueprintEnum Value)
{
	EventReceivedCount++;
	AtomicEventCount.fetch_add(1);
	LastNonBlueprintEnumValue = Value;
	if (UE_LOG_ACTIVE(LogGameEventSystemTest, Verbose))
	{
		UE_LOG(LogGameEventSystemTest, Verbose, TEXT("OnNonBlueprintEnumEvent: received, value=%d"), static_cast<int32>(Value));
	}
}

UGameEventTestReceiver* FGameEventTestHelper::CreateTestReceiver(UObject* Outer)
{
	if (!Outer)
	{
		Outer = GetTransientPackage();
	}
	
	UGameEventTestReceiver* TestReceiver = NewObject<UGameEventTestReceiver>(Outer);
	TestReceiver->ResetTestState();
	return TestReceiver;
}

UComplexTestObject* FGameEventTestHelper::CreateComplexTestObject(UObject* Outer)
{
	if (!Outer)
	{
		Outer = GetTransientPackage();
	}
	
	return NewObject<UComplexTestObject>(Outer);
}

UObject* FGameEventTestHelper::CreateTestWorldContext()
{
	if (GEngine && GEngine->GetWorldContexts().Num() > 0)
	{
		return GEngine->GetWorldContexts()[0].World();
	}
	return nullptr;
}

void FGameEventTestHelper::CleanupTestEnvironment()
{
	if (TSharedPtr<FGameEventManager> EventManager = FGameEventManager::Get())
	{
		EventManager->Clear();
	}
}

bool FGameEventTestHelper::VerifyEventReceived(UGameEventTestReceiver* Receiver, int32 ExpectedCount)
{
	if (!Receiver)
	{
		return false;
	}
	return Receiver->EventReceivedCount >= ExpectedCount;
}

void FGameEventTestHelper::WaitForEventProcessing(float MaxWaitTime)
{
	const double StartTime = FPlatformTime::Seconds();
	while ((FPlatformTime::Seconds() - StartTime) < MaxWaitTime)
	{
		FPlatformProcess::Sleep(0.001f); // 1毫秒
	}
}

double FGameEventTestHelper::MeasureEventPerformance(TFunction<void()> TestFunction, int32 Iterations)
{
	if (Iterations <= 0)
	{
		return 0.0;
	}
	
	double TotalTime = 0.0;
	
	for (int32 i = 0; i < Iterations; ++i)
	{
		double StartTime = FPlatformTime::Seconds();
		TestFunction();
		double EndTime = FPlatformTime::Seconds();
		TotalTime += (EndTime - StartTime);
	}
	
	return (TotalTime / Iterations) * 1000.0; // 转换为毫秒
}

FSimpleTestStruct FGameEventTestHelper::CreateTestSimpleStruct(int32 IntValue, const FString& StringValue, bool bBoolValue)
{
	return FSimpleTestStruct(IntValue, StringValue, bBoolValue);
}

FComplexTestStruct FGameEventTestHelper::CreateTestComplexStruct(int32 Id, const FString& Name, EGameEventPriority Priority)
{
	FComplexTestStruct Result;
	Result.Id = Id;
	Result.Name = Name;
	Result.Priority = Priority;
	Result.Position = FVector(Id * 10.0f, Id * 20.0f, Id * 30.0f);
	
	for (int32 i = 0; i < 5; ++i)
	{
		Result.Values.Add(Id + i);
	}
	
	Result.Properties.Add(TEXT("测试属性1"), Id * 1.5f);
	Result.Properties.Add(TEXT("测试属性2"), Id * 2.5f);
	
	return Result;
}

FNestedContainerStruct FGameEventTestHelper::CreateTestNestedStruct()
{
	FNestedContainerStruct Result;
	
	for (int32 i = 0; i < 3; ++i)
	{
		TArray<int32> InnerArray;
		for (int32 j = 0; j < 4; ++j)
		{
			InnerArray.Add(i * 10 + j);
		}
		Result.NestedIntArrays.Add(InnerArray);
	}
	
	for (int32 i = 0; i < 3; ++i)
	{
		FString Key = FString::Printf(TEXT("键_%d"), i);
		TArray<float> FloatArray;
		for (int32 j = 0; j < 3; ++j)
		{
			FloatArray.Add(i * 1.5f + j * 0.5f);
		}
		Result.StringToFloatArrayMap.Add(Key, FloatArray);
	}
	
	for (int32 i = 0; i < 4; ++i)
	{
		FSimpleTestStruct TestStruct;
		TestStruct.IntValue = i * 100;
		TestStruct.StringValue = FString::Printf(TEXT("嵌套结构体_%d"), i);
		TestStruct.bBoolValue = (i % 2 == 0);
		Result.StructArray.Add(TestStruct);
	}
	
	return Result;
}

bool FGameEventTestHelper::AreEqual(const FSimpleTestStruct& A, const FSimpleTestStruct& B)
{
	return A == B;
}

bool FGameEventTestHelper::AreEqual(const FComplexTestStruct& A, const FComplexTestStruct& B)
{
	return A == B;
}

TArray<int32> FGameEventTestHelper::GenerateRandomIntArray(int32 Size)
{
	TArray<int32> Result;
	for (int32 i = 0; i < Size; ++i)
	{
		Result.Add(FMath::RandRange(-1000, 1000));
	}
	return Result;
}

TArray<FString> FGameEventTestHelper::GenerateRandomStringArray(int32 Size)
{
	TArray<FString> Result;
	for (int32 i = 0; i < Size; ++i)
	{
		Result.Add(FString::Printf(TEXT("随机字符串_%d_%d"), i, FMath::RandRange(1, 9999)));
	}
	return Result;
}

TMap<FString, int32> FGameEventTestHelper::GenerateRandomStringToIntMap(int32 Size)
{
	TMap<FString, int32> Result;
	for (int32 i = 0; i < Size; ++i)
	{
		FString Key = FString::Printf(TEXT("键_%d"), i);
		int32 Value = FMath::RandRange(-100, 100);
		Result.Add(Key, Value);
	}
	return Result;
}

void FGameEventTestHelper::RunMultiThreadTest(TFunction<void()> TestFunction, int32 ThreadCount, int32 IterationsPerThread)
{
	TArray<TFuture<void>> Futures;
	
	for (int32 ThreadIndex = 0; ThreadIndex < ThreadCount; ++ThreadIndex)
	{
		TFuture<void> Future = Async(EAsyncExecution::Thread, [TestFunction, IterationsPerThread]()
		{
			for (int32 i = 0; i < IterationsPerThread; ++i)
			{
				TestFunction();
			}
		});
		
		Futures.Add(MoveTemp(Future));
	}
	
	for (auto& Future : Futures)
	{
		Future.Wait();
	}
}

bool FGameEventTestHelper::RunStressTest(TFunction<void()> TestFunction, int32 TotalIterations, float MaxTimeSeconds)
{
	const double StartTime = FPlatformTime::Seconds();
	
	for (int32 i = 0; i < TotalIterations; ++i)
	{
		TestFunction();
		
		if ((FPlatformTime::Seconds() - StartTime) > MaxTimeSeconds)
		{
			UE_LOG(LogGameEventSystemTest, Warning, TEXT("RunStressTest: timed out, completed=%d max_sec=%.2f"), i + 1, MaxTimeSeconds);
			return false;
		}
	}
	
	const double EndTime = FPlatformTime::Seconds();
	const double TotalTime = EndTime - StartTime;
	
	UE_LOG(LogGameEventSystemTest, Log, TEXT("RunStressTest: completed, iterations=%d total_sec=%.3f avg_sec=%.6f"),
	       TotalIterations, TotalTime, TotalTime / TotalIterations);
	
	return true;
} 