#include "GameEventTestRunner.h"
#include "GameEventBlueprintLibrary.h"
#include "GameEventManager.h"
#include "GameEventPropertyHelper.h"
#include "GameEventSystemSettings.h"
#include "Async/Async.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/GarbageCollection.h"
#include "UObject/UnrealType.h"

namespace
{
	/** 构造统一的失败信息字符串并统一返回 false，简化用例断言写法 */
	bool FailCase(FString& OutDetail, const FString& Reason)
	{
		OutDetail = Reason;
		return false;
	}

	/** 通过反射比对指定 UProperty（含结构体、容器）的值是否相等 */
	bool CompareReflectedPropertyByName(const UObject* Obj, const FName PropAName, const FName PropBName, FString& OutError)
	{
		if (!Obj)
		{
			OutError = TEXT("Target object is null");
			return false;
		}
		const FProperty* PropA = Obj->GetClass()->FindPropertyByName(PropAName);
		const FProperty* PropB = Obj->GetClass()->FindPropertyByName(PropBName);
		if (!PropA || !PropB)
		{
			OutError = FString::Printf(TEXT("Missing property: %s or %s"), *PropAName.ToString(), *PropBName.ToString());
			return false;
		}
		if (!PropA->SameType(PropB))
		{
			OutError = FString::Printf(TEXT("Property type mismatch: %s vs %s"), *PropAName.ToString(), *PropBName.ToString());
			return false;
		}
		const void* PtrA = PropA->ContainerPtrToValuePtr<void>(Obj);
		const void* PtrB = PropB->ContainerPtrToValuePtr<void>(Obj);
		if (!PropA->Identical(PtrA, PtrB))
		{
			OutError = FString::Printf(TEXT("Property value mismatch between %s and %s"), *PropAName.ToString(), *PropBName.ToString());
			return false;
		}
		return true;
	}

	/** 比较两张 TMap<K, V> 的键值集合是否完全一致 */
	template<typename K, typename V>
	bool MapsEqual(const TMap<K, V>& A, const TMap<K, V>& B)
	{
		if (A.Num() != B.Num())
		{
			return false;
		}
		for (const TPair<K, V>& Pair : A)
		{
			const V* OtherVal = B.Find(Pair.Key);
			if (!OtherVal || *OtherVal != Pair.Value)
			{
				return false;
			}
		}
		return true;
	}

	/** 比较两张浮点值 TMap 是否在容差内一致 */
	bool FloatMapsEqual(const TMap<int32, float>& A, const TMap<int32, float>& B, float Tol = 0.001f)
	{
		if (A.Num() != B.Num())
		{
			return false;
		}
		for (const TPair<int32, float>& Pair : A)
		{
			const float* OtherVal = B.Find(Pair.Key);
			if (!OtherVal || !FMath::IsNearlyEqual(*OtherVal, Pair.Value, Tol))
			{
				return false;
			}
		}
		return true;
	}

	/** 比较两个 TSet<T> 的元素集合是否完全一致 */
	template<typename T>
	bool SetsEqual(const TSet<T>& A, const TSet<T>& B)
	{
		if (A.Num() != B.Num())
		{
			return false;
		}
		for (const T& Elem : A)
		{
			if (!B.Contains(Elem))
			{
				return false;
			}
		}
		return true;
	}

	/** 构造示例 FGESComplexStruct 供多处用例复用 */
	FGESComplexStruct MakeSampleComplexStruct(int32 Id, const FString& Name)
	{
		FGESComplexStruct S;
		S.Id = Id;
		S.Name = Name;
		S.EnumVal = EGESTestEnum::Gamma;
		S.Position = FVector(10.5 * Id, -20.25 * Id, 30.75 * Id);
		S.Rotation = FRotator(15.0, 45.0, -30.0);
		S.Color = FLinearColor(0.2f, 0.4f, 0.6f, 1.0f);
		S.IntList = { Id, Id + 1, Id + 2, Id + 3 };
		S.ScoreMap = { { TEXT("Alpha"), 1.5f * Id }, { TEXT("Beta"), -2.25f } };
		return S;
	}
}

void UGESTestRunner::ConfigureBlueprintClasses(
	TSubclassOf<UGESBPFuncModeTestBase> InFuncModeClass,
	TSubclassOf<UGESBPDelegateModeTestBase> InDelegateModeClass,
	TSubclassOf<UGESBPCrossLayerTestBase> InCrossLayerClass,
	TSubclassOf<UGESBPMultiSenderTestBase> InMultiSenderClass,
	TSubclassOf<UGESBPMultiListenerTestBase> InMultiListenerAClass,
	TSubclassOf<UGESBPMultiListenerTestBase> InMultiListenerBClass,
	TSubclassOf<UGESBPMultiListenerTestBase> InMultiListenerCClass)
{
	FuncModeBPClass = InFuncModeClass;
	DelegateModeBPClass = InDelegateModeClass;
	CrossLayerBPClass = InCrossLayerClass;
	MultiBPSenderBPClass = InMultiSenderClass;
	MultiBPListenerABPClass = InMultiListenerAClass;
	MultiBPListenerBBPClass = InMultiListenerBClass;
	MultiBPListenerCBPClass = InMultiListenerCClass;
}

void UGESTestRunner::ClearResults()
{
	Results.Empty();
	OnTestsUpdated.Broadcast();
}

void UGESTestRunner::RunAllSuites()
{
	Results.Empty();

	RunCppCoreSuite();
	RunCppDataTypesSuite();
	RunCppConcurrencySuite();
	RunBPFuncModeSuite();
	RunBPDelegateModeSuite();
	RunCrossLayerSuite();
	RunMultiBlueprintSuite();

	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->Clear();
	}

	const FString ReportPath = WriteReportFile();
	UE_LOG(LogGESRuntimeTest, Display, TEXT("========================================"));
	UE_LOG(LogGESRuntimeTest, Display, TEXT("GameEventSystem 全部测试完成: 总计=%d, 通过=%d, 失败=%d, 总耗时=%.2fms"),
	       Results.Num(), GetPassedCount(), GetFailedCount(), GetTotalDurationMs());
	UE_LOG(LogGESRuntimeTest, Display, TEXT("测试报告已写入: %s"), *ReportPath);
	UE_LOG(LogGESRuntimeTest, Display, TEXT("========================================"));

	OnTestsUpdated.Broadcast();
}

void UGESTestRunner::RunSingleSuite(int32 SuiteIndex)
{
	Results.Empty();

	switch (SuiteIndex)
	{
	case 0: RunCppCoreSuite(); break;
	case 1: RunCppDataTypesSuite(); break;
	case 2: RunCppConcurrencySuite(); break;
	case 3: RunBPFuncModeSuite(); break;
	case 4: RunBPDelegateModeSuite(); break;
	case 5: RunCrossLayerSuite(); break;
	default: RunAllSuites(); return;
	}

	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->Clear();
	}

	OnTestsUpdated.Broadcast();
}

int32 UGESTestRunner::GetPassedCount() const
{
	int32 Count = 0;
	for (const FGESTestCaseResult& Item : Results)
	{
		if (Item.bPassed)
		{
			Count++;
		}
	}
	return Count;
}

int32 UGESTestRunner::GetFailedCount() const
{
	return Results.Num() - GetPassedCount();
}

double UGESTestRunner::GetTotalDurationMs() const
{
	double Total = 0.0;
	for (const FGESTestCaseResult& Item : Results)
	{
		Total += Item.DurationMs;
	}
	return Total;
}

FString UGESTestRunner::WriteReportFile() const
{
	FString Report;
	Report += FString::Printf(TEXT("GameEventSystem Runtime Test Report\nTotal: %d | Passed: %d | Failed: %d | Duration: %.2f ms\n\n"),
	                          Results.Num(), GetPassedCount(), GetFailedCount(), GetTotalDurationMs());

	for (const FGESTestCaseResult& Item : Results)
	{
		Report += FString::Printf(TEXT("[%s] [%s] %s (%.2f ms) - %s\n"),
		                          Item.bPassed ? TEXT("PASS") : TEXT("FAIL"),
		                          *Item.Category,
		                          *Item.Name,
		                          Item.DurationMs,
		                          *Item.Detail);
	}

	const FString ReportPath = FPaths::Combine(FPaths::ProjectLogDir(), TEXT("GESTestReport.txt"));
	FFileHelper::SaveStringToFile(Report, *ReportPath, FFileHelper::EEncodingOptions::ForceUTF8);
	return ReportPath;
}

void UGESTestRunner::RunCase(const FString& Category, const FString& Name, TFunctionRef<bool(FString& OutDetail)> Body)
{
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->Clear();
	}

	FString Detail;
	const double Start = FPlatformTime::Seconds();
	const bool bPassed = Body(Detail);
	const double ElapsedMs = (FPlatformTime::Seconds() - Start) * 1000.0;

	if (Detail.IsEmpty())
	{
		Detail = bPassed ? TEXT("全部断言通过") : TEXT("断言失败");
	}

	FGESTestCaseResult& Entry = Results.Emplace_GetRef();
	Entry.Category = Category;
	Entry.Name = Name;
	Entry.bPassed = bPassed;
	Entry.Detail = Detail;
	Entry.DurationMs = ElapsedMs;

	if (bPassed)
	{
		UE_LOG(LogGESRuntimeTest, Display, TEXT("[PASS] [%s] %s (%.2f ms) - %s"), *Category, *Name, ElapsedMs, *Detail);
	}
	else
	{
		UE_LOG(LogGESRuntimeTest, Error, TEXT("[FAIL] [%s] %s (%.2f ms) - %s"), *Category, *Name, ElapsedMs, *Detail);
	}
}

UObject* UGESTestRunner::GetEffectiveWorldContext() const
{
	if (UWorld* World = GetWorld())
	{
		return World;
	}
	return const_cast<UGESTestRunner*>(this);
}

// ============================================================================
// Suite 1: C++ 核心功能
// ============================================================================
void UGESTestRunner::RunCppCoreSuite()
{
	const FString Cat = TEXT("C++ 核心功能");
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	UObject* WorldCtx = GetEffectiveWorldContext();

	RunCase(Cat, TEXT("1.1 EventId / PropertyContext / ListenerContext / Settings 基础类型"), [&](FString& OutDetail) -> bool
	{
		FPropertyContext EmptyProp;
		if (EmptyProp.IsValid())
		{
			return FailCase(OutDetail, TEXT("默认 FPropertyContext 应无效"));
		}

		int32 DummyVal = 10;
		FProperty* IntProp = FGameEventPropertyHelper::GetPropertyForType<int32>(WorldCtx, DummyVal);
		FPropertyContext ValidProp(IntProp, &DummyVal);
		if (!ValidProp.IsValid())
		{
			return FailCase(OutDetail, TEXT("带有效属性与指针的 FPropertyContext 应有效"));
		}
		ValidProp.Clean();
		if (ValidProp.IsValid())
		{
			return FailCase(OutDetail, TEXT("Clean() 后 FPropertyContext 应无效"));
		}

		FEventId EmptyId;
		if (EmptyId.IsValid())
		{
			return FailCase(OutDetail, TEXT("空 FEventId 应无效"));
		}

		const FEventId StrId(TEXT("GESTest.Cpp.TagEvent"));
		const FEventId TagId(TAG_GESTest_Cpp_TagEvent);
		if (!StrId.IsValid() || !TagId.IsValid() || StrId != TagId || GetTypeHash(StrId) != GetTypeHash(TagId))
		{
			return FailCase(OutDetail, TEXT("同名的 String FEventId 与 GameplayTag FEventId 应相等且哈希一致"));
		}

		if (!FEventId::TagToEventName(FGameplayTag()).IsEmpty())
		{
			return FailCase(OutDetail, TEXT("无效 GameplayTag 转事件名应为空"));
		}

		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);
		FListenerContext FuncCtx;
		FuncCtx.Receiver = Recv;
		FuncCtx.FunctionName = TEXT("OnNoParam");
		if (!FuncCtx.LinkFunction() || !FuncCtx.IsValid() || FuncCtx.GetListenerKind() != EGameEventListenerKind::Function || FuncCtx.GetCanonicalIdentifier() != TEXT("OnNoParam"))
		{
			return FailCase(OutDetail, TEXT("UFunction 类型 FListenerContext 链接或标识异常"));
		}

		FListenerContext DelCtx;
		DelCtx.Receiver = Recv;
		DelCtx.PropertyDelegate.BindUFunction(Recv, TEXT("OnPropertyDelegate"));
		if (!DelCtx.IsBoundToDelegate() || DelCtx.GetListenerKind() != EGameEventListenerKind::Delegate)
		{
			return FailCase(OutDetail, TEXT("Delegate 类型 FListenerContext 判定异常"));
		}

		if (UGameEventSystemSettings::Get() == nullptr)
		{
			return FailCase(OutDetail, TEXT("UGameEventSystemSettings::Get() 不应为空"));
		}

		OutDetail = TEXT("EventId(String/Tag)、PropertyContext、ListenerContext 与 Settings 均验证通过");
		return true;
	});

	RunCase(Cat, TEXT("1.2 监听器增删、去重、查询与 SpecificTarget 精准派发"), [&](FString& OutDetail) -> bool
	{
		UGESCppTestReceiver* RecvA = NewObject<UGESCppTestReceiver>(this);
		UGESCppTestReceiver* RecvB = NewObject<UGESCppTestReceiver>(this);
		const FEventId Ev1(TEXT("Core.Lifecycle.1"));
		const FEventId Ev2(TEXT("Core.Lifecycle.2"));

		if (Manager->HasEvent(Ev1) || Manager->GetEventListenerCount(Ev1) != 0)
		{
			return FailCase(OutDetail, TEXT("未注册事件前 HasEvent 应为 false 且数量为 0"));
		}

		// 重复注册去重
		Manager->AddListenerFunction(Ev1, RecvA, TEXT("OnNoParam"));
		Manager->AddListenerFunction(Ev1, RecvA, TEXT("OnNoParam"));
		Manager->AddListenerFunction(Ev1, RecvA, TEXT("OnNoParamSecond"));
		Manager->AddListenerFunction(Ev1, RecvB, TEXT("OnNoParam"));
		Manager->AddListenerFunction(Ev2, RecvA, TEXT("OnInt32"));
		Manager->AddListenerFunction(Ev2, RecvB, TEXT("OnInt32"));

		if (!Manager->HasEvent(Ev1) || Manager->GetEventListenerCount(Ev1) != 3)
		{
			return FailCase(OutDetail, FString::Printf(TEXT("去重后 Ev1 监听数应为 3，实际为 %d"), Manager->GetEventListenerCount(Ev1)));
		}

		Manager->SendEvent(Ev1, WorldCtx, false);
		if (RecvA->ReceivedCount != 1 || RecvA->SecondCallbackCount != 1 || RecvB->ReceivedCount != 1)
		{
			return FailCase(OutDetail, TEXT("广播 Ev1 后各监听器回调次数不符合预期"));
		}

		// SpecificTarget 精准派发（仅触发 RecvB，不触发 RecvA）
		RecvA->ResetState();
		RecvB->ResetState();
		FListenerContext TargetB;
		TargetB.Receiver = RecvB;
		TargetB.FunctionName = TEXT("OnNoParam");
		TargetB.LinkFunction();

		FEventContext TargetedCtx;
		TargetedCtx.EventId = Ev1;
		TargetedCtx.WorldContext = WorldCtx;
		TargetedCtx.bPinned = false;
		TargetedCtx.SpecificTarget = &TargetB;
		Manager->SendEvent(TargetedCtx);
		if (RecvA->ReceivedCount != 0 || RecvB->ReceivedCount != 1)
		{
			return FailCase(OutDetail, TEXT("SpecificTarget 精准派发应仅触发目标接收者"));
		}

		// 仅移除 RecvA 的单个函数
		Manager->RemoveListener(Ev1, RecvA, TEXT("OnNoParam"));
		if (Manager->GetEventListenerCount(Ev1) != 2)
		{
			return FailCase(OutDetail, TEXT("移除单个函数后 Ev1 监听数应为 2"));
		}

		// 按单事件移除 RecvA，不影响 Ev2
		Manager->RemoveAllListenersForReceiver(Ev1, RecvA);
		if (Manager->GetEventListenerCount(Ev1) != 1 || Manager->GetEventListenerCount(Ev2) != 2)
		{
			return FailCase(OutDetail, TEXT("按单事件移除 RecvA 时不应影响 Ev2"));
		}

		// 全局移除 RecvB，Ev1 应自动从 EventMap 清理，Ev2 保留 RecvA
		Manager->RemoveAllListenersForReceiver(RecvB);
		if (Manager->HasEvent(Ev1) || Manager->GetEventListenerCount(Ev2) != 1)
		{
			return FailCase(OutDetail, TEXT("全局移除 RecvB 后 Ev1 应被自动清理且 Ev2 仅剩 RecvA"));
		}

		Manager->RemoveAllListenersForReceiver(RecvA);
		if (Manager->HasEvent(Ev2))
		{
			return FailCase(OutDetail, TEXT("全部监听移除后 Ev2 应被清理"));
		}

		OutDetail = TEXT("去重、多函数/多接收者、SpecificTarget、单事件/全局移除及空事件自动清理均通过");
		return true;
	});

	RunCase(Cat, TEXT("1.3 Pinned 深拷贝、覆写、Unpin 及回调内 Unpin 安全"), [&](FString& OutDetail) -> bool
	{
		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);
		const FEventId PinnedNoParam(TEXT("Core.Pinned.NoParam"));
		const FEventId PinnedData(TEXT("Core.Pinned.Data"));

		// 0 参数 Pinned
		Manager->SendEvent(PinnedNoParam, WorldCtx, true);
		if (!Manager->HasEvent(PinnedNoParam))
		{
			return FailCase(OutDetail, TEXT("无监听者发送 Pinned 事件后 HasEvent 应为 true"));
		}
		Manager->AddListenerFunction(PinnedNoParam, Recv, TEXT("OnNoParam"));
		if (Recv->ReceivedCount != 1)
		{
			return FailCase(OutDetail, TEXT("后注册 0 参数监听者应立即收到 Pinned 事件"));
		}

		// 栈变量深拷贝（发送后立即篡改并离开作用域）
		{
			FString LocalStr = TEXT("PinnedPayload_V1");
			TArray<int32> LocalArr = { 10, 20, 30 };
			Manager->SendEvent(PinnedData, WorldCtx, true, LocalStr, LocalArr);
			LocalStr = TEXT("Mutated");
			LocalArr.Empty();
		}

		FString GotStr;
		TArray<int32> GotArr;
		bool bMidUnpinOk = false;
		Manager->AddLambdaListener(PinnedData, Recv, [&](const FString& S, const TArray<int32>& A)
		{
			GotStr = S;
			GotArr = A;
			// 在回调内部执行 Unpin，验证快照引用安全
			Manager->UnpinEvent(PinnedData);
			bMidUnpinOk = true;
		});

		if (!bMidUnpinOk || GotStr != TEXT("PinnedPayload_V1") || GotArr != TArray<int32>{ 10, 20, 30 })
		{
			return FailCase(OutDetail, TEXT("Pinned 深拷贝数据或回调内 Unpin 异常"));
		}

		// Unpin 后再注册不应立即触发
		bool bLateTriggered = false;
		Manager->AddLambdaListener(PinnedData, Recv, [&](const FString&, const TArray<int32>&)
		{
			bLateTriggered = true;
		});
		if (bLateTriggered)
		{
			return FailCase(OutDetail, TEXT("Unpin 后新注册的监听者不应立即触发"));
		}

		// 再次 Pinned 覆写 -> 非 Pinned 清除
		const FEventId OverwriteEv(TEXT("Core.Pinned.Overwrite"));
		Manager->SendEvent(OverwriteEv, WorldCtx, true, 100);
		Manager->SendEvent(OverwriteEv, WorldCtx, true, 200);
		Recv->ResetState();
		Manager->AddListenerFunction(OverwriteEv, Recv, TEXT("OnInt32"));
		if (Recv->LastInt32 != 200)
		{
			return FailCase(OutDetail, TEXT("第二次 Pinned 应覆写前一次载荷为 200"));
		}

		Manager->SendEvent(OverwriteEv, WorldCtx, false, 300);
		int32 PostUnpinCount = 0;
		Manager->AddLambdaListener(OverwriteEv, Recv, [&](int32) { PostUnpinCount++; });
		if (PostUnpinCount != 0)
		{
			return FailCase(OutDetail, TEXT("非 Pinned 发送应清除旧的 Pinned 状态"));
		}

		// 对不存在与已 Unpin 的事件重复 Unpin 不应崩溃
		Manager->UnpinEvent(OverwriteEv);
		Manager->UnpinEvent(FEventId(TEXT("Core.Pinned.NotExist")));

		OutDetail = TEXT("0参数/多参数深拷贝、回调内 Unpin、覆写清除与幂等 Unpin 全部通过");
		return true;
	});

	RunCase(Cat, TEXT("1.4 Pinned 事件 UObject / 容器 GC 保活与 Unpin 后释放"), [&](FString& OutDetail) -> bool
	{
		const FEventId EvObj(TEXT("Core.GC.PinnedObj"));
		const FEventId EvStruct(TEXT("Core.GC.PinnedStruct"));
		const FEventId EvArray(TEXT("Core.GC.PinnedArray"));
		const FEventId EvSet(TEXT("Core.GC.PinnedSet"));
		const FEventId EvMap(TEXT("Core.GC.PinnedMap"));

		TWeakObjectPtr<UGESTestObject> WeakDirect;
		TWeakObjectPtr<UGESTestObject> WeakInStruct;
		TWeakObjectPtr<UGESTestObject> WeakInStructArr;
		TWeakObjectPtr<UGESTestObject> WeakInArr;
		TWeakObjectPtr<UGESTestObject> WeakInSet;
		TWeakObjectPtr<UGESTestObject> WeakInMap;

		{
			UGESTestObject* ObjDirect = NewObject<UGESTestObject>(GetTransientPackage());
			ObjDirect->ObjectId = 101;
			WeakDirect = ObjDirect;

			UGESTestObject* ObjStruct = NewObject<UGESTestObject>(GetTransientPackage());
			ObjStruct->ObjectId = 102;
			WeakInStruct = ObjStruct;

			UGESTestObject* ObjStructArr = NewObject<UGESTestObject>(GetTransientPackage());
			ObjStructArr->ObjectId = 103;
			WeakInStructArr = ObjStructArr;

			UGESTestObject* ObjArr = NewObject<UGESTestObject>(GetTransientPackage());
			ObjArr->ObjectId = 104;
			WeakInArr = ObjArr;

			UGESTestObject* ObjSet = NewObject<UGESTestObject>(GetTransientPackage());
			ObjSet->ObjectId = 105;
			WeakInSet = ObjSet;

			UGESTestObject* ObjMap = NewObject<UGESTestObject>(GetTransientPackage());
			ObjMap->ObjectId = 106;
			WeakInMap = ObjMap;

			FGESObjectHolderStruct Holder;
			Holder.HeldObject = ObjStruct;
			Holder.HeldArray.Add(ObjStructArr);

			TArray<UGESTestObject*> ObjArray = { ObjArr };
			TSet<UGESTestObject*> ObjSetContainer = { ObjSet };
			TMap<int32, UGESTestObject*> ObjMapContainer;
			ObjMapContainer.Add(1, ObjMap);

			Manager->SendEvent(EvObj, WorldCtx, true, ObjDirect);
			Manager->SendEvent(EvStruct, WorldCtx, true, Holder);
			Manager->SendEvent(EvArray, WorldCtx, true, ObjArray);
			Manager->SendEvent(EvSet, WorldCtx, true, ObjSetContainer);
			Manager->SendEvent(EvMap, WorldCtx, true, ObjMapContainer);
		}

		// 强制执行一次完整 GC，Pinned 引用应保证全部 6 个 UObject 存活
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);

		if (!WeakDirect.IsValid() || !WeakInStruct.IsValid() || !WeakInStructArr.IsValid() ||
		    !WeakInArr.IsValid() || !WeakInSet.IsValid() || !WeakInMap.IsValid())
		{
			return FailCase(OutDetail, TEXT("GC 后 Pinned 事件持有的 UObject 发生意外回收"));
		}

		// 后注册监听者应能完整拿到仍存活的对象
		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);
		Manager->AddListenerFunction(EvObj, Recv, TEXT("OnTestObject"));
		Manager->AddListenerFunction(EvStruct, Recv, TEXT("OnObjectHolderStruct"));
		if (!Recv->LastTestObject.IsValid() || Recv->LastTestObject->ObjectId != 101 ||
		    Recv->LastObjectHolderStruct.HeldObject == nullptr || Recv->LastObjectHolderStruct.HeldObject->ObjectId != 102)
		{
			return FailCase(OutDetail, TEXT("GC 后后注册监听者收到的 Pinned UObject 数据异常"));
		}

		// 解除全部 Pinned 并清空局部强引用，再触发 GC 应全部释放，防止内存泄漏
		Recv->ResetState();
		Manager->RemoveAllListenersForReceiver(Recv);
		Manager->UnpinEvent(EvObj);
		Manager->UnpinEvent(EvStruct);
		Manager->UnpinEvent(EvArray);
		Manager->UnpinEvent(EvSet);
		Manager->UnpinEvent(EvMap);

		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);

		if (WeakDirect.IsValid() || WeakInStruct.IsValid() || WeakInStructArr.IsValid() ||
		    WeakInArr.IsValid() || WeakInSet.IsValid() || WeakInMap.IsValid())
		{
			return FailCase(OutDetail, TEXT("Unpin 并 GC 后仍有 UObject 未释放，疑似存在引用泄漏"));
		}

		OutDetail = TEXT("直接对象/结构体/Array/Set/Map 内 UObject 在 Pinned 期保活且 Unpin 后彻底回收");
		return true;
	});

	RunCase(Cat, TEXT("1.5 陈旧 GC 接收者自动清理"), [&](FString& OutDetail) -> bool
	{
		const FEventId StaleEv(TEXT("Core.GC.StaleReceiver"));
		TWeakObjectPtr<UGESCppTestReceiver> WeakStale;
		{
			UGESCppTestReceiver* TempRecv = NewObject<UGESCppTestReceiver>(GetTransientPackage());
			WeakStale = TempRecv;
			Manager->AddListenerFunction(StaleEv, TempRecv, TEXT("OnInt32"));
			Manager->AddLambdaListener(StaleEv, TempRecv, [](int32) {});
		}

		if (Manager->GetEventListenerCount(StaleEv) != 2)
		{
			return FailCase(OutDetail, TEXT("注册后初始监听数应为 2"));
		}

		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		if (WeakStale.IsValid())
		{
			return FailCase(OutDetail, TEXT("无强引用接收者应已被 GC 回收"));
		}

		// 发送事件应安全跳过并自动清理失效监听
		if (!Manager->SendEvent(StaleEv, WorldCtx, false, 42))
		{
			return FailCase(OutDetail, TEXT("向已失效监听者事件派发应安全返回 true"));
		}
		if (Manager->HasEvent(StaleEv) || Manager->GetEventListenerCount(StaleEv) != 0)
		{
			return FailCase(OutDetail, TEXT("SendEvent 后失效监听与空事件应被自动清理"));
		}

		OutDetail = TEXT("GC 回收的接收者在 SendEvent 时自动安全清理");
		return true;
	});

	RunCase(Cat, TEXT("1.6 参数校验、多态继承、Enum/Byte 兼容与不匹配拒绝"), [&](FString& OutDetail) -> bool
	{
		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);

		// GetFunctionParameters：应排除返回值与非引用 Out 参数，包含 Reference 参数
		TArray<FProperty*> OutFuncParams;
		FGameEventManager::GetFunctionParameters(Recv->FindFunction(TEXT("OnReturnAndOutParam")), OutFuncParams);
		if (OutFuncParams.Num() != 1)
		{
			return FailCase(OutDetail, FString::Printf(TEXT("OnReturnAndOutParam 输入参数数应为 1，实际为 %d"), OutFuncParams.Num()));
		}
		TArray<FProperty*> RefFuncParams;
		FGameEventManager::GetFunctionParameters(Recv->FindFunction(TEXT("OnRefParam")), RefFuncParams);
		if (RefFuncParams.Num() != 1)
		{
			return FailCase(OutDetail, TEXT("OnRefParam 应识别 UPARAM(ref) 为 1 个参数"));
		}

		// 对象多态：子类 -> 父类 & UObject* 允许；父类 -> 子类 & 无关类拒绝
		const FEventId EvPoly(TEXT("Core.Compat.Poly"));
		Manager->AddListenerFunction(EvPoly, Recv, TEXT("OnTestObject"));
		Manager->AddListenerFunction(EvPoly, Recv, TEXT("OnUObject"));
		Manager->AddListenerFunction(EvPoly, Recv, TEXT("OnChildObject"));

		UGESChildTestObject* ChildObj = NewObject<UGESChildTestObject>(this);
		ChildObj->ObjectId = 55;
		Manager->SendEvent(EvPoly, WorldCtx, false, ChildObj);
		if (Recv->LastTestObject.Get() != ChildObj || Recv->LastUObject.Get() != ChildObj || Recv->LastChildObject.Get() != ChildObj)
		{
			return FailCase(OutDetail, TEXT("子类对象应同时兼容父类、UObject 与子类监听器"));
		}

		Recv->ResetState();
		UGESTestObject* BaseObj = NewObject<UGESTestObject>(this);
		BaseObj->ObjectId = 66;
		Manager->SendEvent(EvPoly, WorldCtx, false, BaseObj);
		if (Recv->LastTestObject.Get() != BaseObj || Recv->LastChildObject.IsValid())
		{
			return FailCase(OutDetail, TEXT("父类对象应兼容父类监听器并拒绝子类监听器"));
		}

		// nullptr / std::nullptr_t 传递
		Recv->ResetState();
		UGESTestObject* NullTestObj = nullptr;
		Manager->SendEvent(EvPoly, WorldCtx, false, NullTestObj);
		if (!Recv->bLastTestObjectWasNull || !Recv->bLastUObjectWasNull)
		{
			return FailCase(OutDetail, TEXT("空对象指针应正常传递并被父类/UObject 监听器接收"));
		}

		// Enum <-> Byte 双向兼容 + 不同 Enum 拒绝
		const FEventId EvEnumCompat(TEXT("Core.Compat.Enum"));
		Manager->AddListenerFunction(EvEnumCompat, Recv, TEXT("OnTestEnum"));
		Manager->AddListenerFunction(EvEnumCompat, Recv, TEXT("OnUInt8"));
		Manager->AddListenerFunction(EvEnumCompat, Recv, TEXT("OnOtherEnum"));

		Recv->ResetState();
		Manager->SendEvent(EvEnumCompat, WorldCtx, false, EGESTestEnum::Delta);
		if (Recv->LastTestEnum != EGESTestEnum::Delta || Recv->LastUInt8 != static_cast<uint8>(EGESTestEnum::Delta) || Recv->LastOtherEnum != EGESOtherEnum::Zero)
		{
			return FailCase(OutDetail, TEXT("EGESTestEnum 应兼容自身与 uint8，且拒绝 EGESOtherEnum"));
		}

		Recv->ResetState();
		const uint8 RawByte = static_cast<uint8>(EGESTestEnum::Epsilon);
		Manager->SendEvent(EvEnumCompat, WorldCtx, false, RawByte);
		if (Recv->LastTestEnum != EGESTestEnum::Epsilon || Recv->LastUInt8 != RawByte)
		{
			return FailCase(OutDetail, TEXT("uint8 应兼容 EGESTestEnum 与 uint8 监听器"));
		}

		// 结构体不匹配与容器元素协变/不匹配
		const FEventId EvStructMismatch(TEXT("Core.Compat.Struct"));
		Manager->AddListenerFunction(EvStructMismatch, Recv, TEXT("OnOtherStruct"));
		Recv->ResetState();
		Manager->SendEvent(EvStructMismatch, WorldCtx, false, FGESSimpleStruct(1, TEXT("X"), true));
		if (Recv->ReceivedCount != 0)
		{
			return FailCase(OutDetail, TEXT("不同结构体类型应被参数校验拒绝"));
		}

		const FEventId EvObjArr(TEXT("Core.Compat.ObjArr"));
		Manager->AddListenerFunction(EvObjArr, Recv, TEXT("OnObjectArray"));
		TArray<UGESChildTestObject*> ChildArr = { ChildObj };
		Recv->ResetState();
		Manager->SendEvent(EvObjArr, WorldCtx, false, ChildArr);
		if (Recv->LastObjectArray.Num() != 1 || Recv->LastObjectArray[0].Get() != ChildObj)
		{
			return FailCase(OutDetail, TEXT("TArray<子类*> 应兼容 TArray<父类*> 监听器"));
		}

		// 参数个数不匹配 + Lambda 类型不匹配安全忽略
		const FEventId EvMismatch(TEXT("Core.Compat.LambdaMismatch"));
		int32 BadLambdaCalled = 0;
		Manager->AddLambdaListener(EvMismatch, Recv, [&](int32, int32) { BadLambdaCalled++; });
		Manager->SendEvent(EvMismatch, WorldCtx, false, 123);
		if (BadLambdaCalled != 0)
		{
			return FailCase(OutDetail, TEXT("参数数量不匹配的 Lambda 不应被调用"));
		}

		OutDetail = TEXT("Out/Return/Ref 识别、多态对象、Enum<->Byte、容器协变及不匹配拒绝均通过");
		return true;
	});

	RunCase(Cat, TEXT("1.7 回调重入安全、异常处理与 FProperty 静态缓存"), [&](FString& OutDetail) -> bool
	{
		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);
		const FEventId EvReent(TEXT("Core.Reent.Main"));
		const FEventId EvNested(TEXT("Core.Reent.Nested"));

		int32 SelfCalls = 0;
		int32 AddedCalls = 0;
		int32 NestedSum = 0;
		FString SelfId;

		Manager->AddLambdaListener(EvNested, Recv, [&](int32 V) { NestedSum += V; });
		SelfId = Manager->AddLambdaListener(EvReent, Recv, [&](int32 V)
		{
			SelfCalls++;
			Manager->RemoveLambdaListener(EvReent, SelfId);
			Manager->AddLambdaListener(EvReent, Recv, [&](int32 NextV) { AddedCalls += NextV; });
			Manager->SendEvent(EvNested, WorldCtx, false, V * 3);
		});

		Manager->SendEvent(EvReent, WorldCtx, false, 4);
		if (SelfCalls != 1 || NestedSum != 12 || AddedCalls != 0)
		{
			return FailCase(OutDetail, TEXT("重入派发快照隔离或嵌套 SendEvent 行为异常"));
		}

		Manager->SendEvent(EvReent, WorldCtx, false, 9);
		if (SelfCalls != 1 || AddedCalls != 9)
		{
			return FailCase(OutDetail, TEXT("自移除与新增监听在下一次派发时行为异常"));
		}

		// 异常与边界输入安全处理
		if (Manager->SendEvent(FEventId(TEXT("")), WorldCtx, false, 1))
		{
			return FailCase(OutDetail, TEXT("空 EventId 发送应返回 false"));
		}
		if (Manager->SendEvent(FEventId(TEXT("Core.NullCtx")), nullptr, false, 1))
		{
			return FailCase(OutDetail, TEXT("空 WorldContext 发送应返回 false"));
		}

		const FEventId BadFuncEv(TEXT("Core.BadFunc"));
		Manager->AddListenerFunction(BadFuncEv, nullptr, TEXT("OnInt32"));
		Manager->AddListenerFunction(BadFuncEv, Recv, TEXT("NonExistentFunctionName"));
		if (Manager->GetEventListenerCount(BadFuncEv) != 0)
		{
			return FailCase(OutDetail, TEXT("无效接收者或不存在函数名不应成功注册"));
		}
		Manager->RemoveLambdaListener(BadFuncEv, TEXT(""));
		Manager->RemoveLambdaListener(BadFuncEv, TEXT("NotExistLambdaId"));

		// FProperty 静态缓存指针复用
		int32 DummyInt = 1;
		TArray<FString> DummyArr;
		FProperty* P1 = FGameEventPropertyHelper::GetPropertyForType<int32>(WorldCtx, DummyInt);
		FProperty* P2 = FGameEventPropertyHelper::GetPropertyForType<int32>(WorldCtx, DummyInt);
		FProperty* A1 = FGameEventPropertyHelper::GetPropertyForType<TArray<FString>>(WorldCtx, DummyArr);
		FProperty* A2 = FGameEventPropertyHelper::GetPropertyForType<TArray<FString>>(WorldCtx, DummyArr);
		if (!P1 || P1 != P2 || !A1 || A1 != A2)
		{
			return FailCase(OutDetail, TEXT("FProperty 缓存未复用同一描述符指针"));
		}

		OutDetail = TEXT("自移除/新增/嵌套重入、空指针/无效函数防护与 FProperty 缓存复用全部通过");
		return true;
	});

	RunCase(Cat, TEXT("1.8 UGameEventBlueprintLibrary 全部 ConvertTo* 转换与守卫"), [&](FString& OutDetail) -> bool
	{
		bool bVal = true, bOut = false;
		uint8 ByteVal = 188, ByteOut = 0;
		EGESTestEnum EnumVal = EGESTestEnum::Epsilon;
		int32 IntVal = -42, IntOut = 0;
		int64 Int64Val = 1234567890123LL, Int64Out = 0;
		float FloatVal = 1.75f, FloatOut = 0.0f;
		double DoubleVal = 6.2831853, DoubleOut = 0.0;
		FString StrVal = TEXT("ConvertTest"), StrOut;
		FText TextVal = FText::FromString(TEXT("TextConvert")), TextOut;
		FName NameVal = FName(TEXT("NameConvert")), NameOut = NAME_None;
		UGESTestObject* ObjVal = NewObject<UGESTestObject>(this);
		UObject* ObjOut = nullptr;

		auto MakeCtx = [&](auto& Var) -> FPropertyContext
		{
			using T = std::decay_t<decltype(Var)>;
			return FPropertyContext(FGameEventPropertyHelper::GetPropertyForType<T>(WorldCtx, Var), &Var);
		};

		if (!UGameEventBlueprintLibrary::ConvertToBoolean(MakeCtx(bVal), bOut) || bOut != true)
			return FailCase(OutDetail, TEXT("ConvertToBoolean 失败"));
		if (!UGameEventBlueprintLibrary::ConvertToByte(MakeCtx(ByteVal), ByteOut) || ByteOut != 188)
			return FailCase(OutDetail, TEXT("ConvertToByte(uint8) 失败"));
		ByteOut = 0;
		if (!UGameEventBlueprintLibrary::ConvertToByte(MakeCtx(EnumVal), ByteOut) || ByteOut != static_cast<uint8>(EGESTestEnum::Epsilon))
			return FailCase(OutDetail, TEXT("ConvertToByte(FEnumProperty) 失败"));
		if (!UGameEventBlueprintLibrary::ConvertToInt(MakeCtx(IntVal), IntOut) || IntOut != -42)
			return FailCase(OutDetail, TEXT("ConvertToInt 失败"));
		if (!UGameEventBlueprintLibrary::ConvertToInt64(MakeCtx(Int64Val), Int64Out) || Int64Out != Int64Val)
			return FailCase(OutDetail, TEXT("ConvertToInt64 失败"));
		if (!UGameEventBlueprintLibrary::ConvertToFloat(MakeCtx(FloatVal), FloatOut) || !FMath::IsNearlyEqual(FloatOut, 1.75f))
			return FailCase(OutDetail, TEXT("ConvertToFloat(float) 失败"));
		FloatOut = 0.0f;
		if (!UGameEventBlueprintLibrary::ConvertToFloat(MakeCtx(DoubleVal), FloatOut) || !FMath::IsNearlyEqual(FloatOut, 6.2831853f, 0.001f))
			return FailCase(OutDetail, TEXT("ConvertToFloat(double->float) 失败"));
		if (!UGameEventBlueprintLibrary::ConvertToDouble(MakeCtx(DoubleVal), DoubleOut) || !FMath::IsNearlyEqual(DoubleOut, DoubleVal, 1e-6))
			return FailCase(OutDetail, TEXT("ConvertToDouble(double) 失败"));
		DoubleOut = 0.0;
		if (!UGameEventBlueprintLibrary::ConvertToDouble(MakeCtx(FloatVal), DoubleOut) || !FMath::IsNearlyEqual(DoubleOut, 1.75, 1e-5))
			return FailCase(OutDetail, TEXT("ConvertToDouble(float->double) 失败"));
		if (!UGameEventBlueprintLibrary::ConvertToString(MakeCtx(StrVal), StrOut) || StrOut != StrVal)
			return FailCase(OutDetail, TEXT("ConvertToString 失败"));
		if (!UGameEventBlueprintLibrary::ConvertToText(MakeCtx(TextVal), TextOut) || TextOut.ToString() != TextVal.ToString())
			return FailCase(OutDetail, TEXT("ConvertToText 失败"));
		if (!UGameEventBlueprintLibrary::ConvertToName(MakeCtx(NameVal), NameOut) || NameOut != NameVal)
			return FailCase(OutDetail, TEXT("ConvertToName 失败"));
		if (!UGameEventBlueprintLibrary::ConvertToObject(MakeCtx(ObjVal), ObjOut) || ObjOut != ObjVal)
			return FailCase(OutDetail, TEXT("ConvertToObject 失败"));

		// Class / SoftObject / SoftClass 通过 UGESBPDelegateModeTestBase 的反射属性构造 FPropertyContext 验证
		UGESBPDelegateModeTestBase* HelperObj = NewObject<UGESBPDelegateModeTestBase>(this);
		HelperObj->PrepareDefaultInputsAndResetOutputs();

		FProperty* ClassProp = HelperObj->GetClass()->FindPropertyByName(TEXT("InClass"));
		FProperty* SoftObjProp = HelperObj->GetClass()->FindPropertyByName(TEXT("InSoftObject"));
		FProperty* SoftClassProp = HelperObj->GetClass()->FindPropertyByName(TEXT("InSoftClass"));

		UClass* OutClass = nullptr;
		TSoftObjectPtr<UObject> OutSoftObj;
		TSoftClassPtr<UObject> OutSoftClass;

		// 注意：InClass 为 TObjectPtr<UClass>（FObjectProperty）或使用 UClass* 属性，此处额外用 UFunction 参数反射验证 FClassProperty
		UFunction* OnClassFunc = UGESCppTestReceiver::StaticClass()->FindFunctionByName(TEXT("OnClass"));
		FProperty* OnClassParm = OnClassFunc ? OnClassFunc->FindPropertyByName(TEXT("Value")) : nullptr;
		UClass* ExpectedClass = UGESChildTestObject::StaticClass();
		if (OnClassParm && OnClassParm->IsA<FClassProperty>())
		{
			if (!UGameEventBlueprintLibrary::ConvertToClass(FPropertyContext(OnClassParm, &ExpectedClass), OutClass) || OutClass != ExpectedClass)
			{
				return FailCase(OutDetail, TEXT("ConvertToClass 失败"));
			}
		}

		if (!UGameEventBlueprintLibrary::ConvertToSoftObject(FPropertyContext(SoftObjProp, SoftObjProp->ContainerPtrToValuePtr<void>(HelperObj)), OutSoftObj) ||
		    OutSoftObj != HelperObj->InSoftObject)
		{
			return FailCase(OutDetail, TEXT("ConvertToSoftObject 失败"));
		}

		if (!UGameEventBlueprintLibrary::ConvertToSoftClass(FPropertyContext(SoftClassProp, SoftClassProp->ContainerPtrToValuePtr<void>(HelperObj)), OutSoftClass) ||
		    OutSoftClass != HelperObj->InSoftClass)
		{
			return FailCase(OutDetail, TEXT("ConvertToSoftClass 失败"));
		}

		// 类型不匹配与无效上下文应返回 false
		if (UGameEventBlueprintLibrary::ConvertToInt(MakeCtx(StrVal), IntOut) ||
		    UGameEventBlueprintLibrary::ConvertToString(FPropertyContext(), StrOut))
		{
			return FailCase(OutDetail, TEXT("无效上下文或类型不匹配时 ConvertTo* 应返回 false"));
		}

		if (UGameEventBlueprintLibrary::TagToEventName(TAG_GESTest_Cpp_TagEvent) != TEXT("GESTest.Cpp.TagEvent"))
		{
			return FailCase(OutDetail, TEXT("TagToEventName 转换结果不匹配"));
		}

		OutDetail = TEXT("全部 14 个 ConvertTo* 接口（含 float<->double、enum->byte、SoftObject/Class/SoftClass）与异常守卫通过");
		return true;
	});
}

// ============================================================================
// Suite 2: C++ 全数据结构
// ============================================================================
void UGESTestRunner::RunCppDataTypesSuite()
{
	const FString Cat = TEXT("C++ 全数据结构");
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	UObject* WorldCtx = GetEffectiveWorldContext();

	RunCase(Cat, TEXT("2.1 全部基础数值与布尔类型（含边界极值，UFunction + Lambda）"), [&](FString& OutDetail) -> bool
	{
		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);

		auto TestRoundTrip = [&](const TCHAR* EvName, const TCHAR* FuncName, auto Val, auto GetFuncVal) -> bool
		{
			using T = std::decay_t<decltype(Val)>;
			const FEventId Ev(EvName);
			T LambdaVal{};
			bool bLambdaHit = false;
			Manager->AddListenerFunction(Ev, Recv, FuncName);
			const FString LId = Manager->AddLambdaListener(Ev, Recv, [&](T V) { bLambdaHit = true; LambdaVal = V; });
			const bool bSent = Manager->SendEvent(Ev, WorldCtx, false, Val);
			Manager->RemoveLambdaListener(Ev, LId);
			Manager->RemoveAllListenersForReceiver(Ev, Recv);
			return bSent && bLambdaHit && (GetFuncVal() == Val) && (LambdaVal == Val);
		};

		if (!TestRoundTrip(TEXT("DT.Bool.T"), TEXT("OnBool"), true, [&]() { return Recv->LastBool; })) return FailCase(OutDetail, TEXT("bool(true) 失败"));
		if (!TestRoundTrip(TEXT("DT.Bool.F"), TEXT("OnBool"), false, [&]() { return Recv->LastBool; })) return FailCase(OutDetail, TEXT("bool(false) 失败"));
		if (!TestRoundTrip(TEXT("DT.I8.Min"), TEXT("OnInt8"), static_cast<int8>(-128), [&]() { return Recv->LastInt8; })) return FailCase(OutDetail, TEXT("int8(min) 失败"));
		if (!TestRoundTrip(TEXT("DT.I8.Max"), TEXT("OnInt8"), static_cast<int8>(127), [&]() { return Recv->LastInt8; })) return FailCase(OutDetail, TEXT("int8(max) 失败"));
		if (!TestRoundTrip(TEXT("DT.U8.Max"), TEXT("OnUInt8"), static_cast<uint8>(255), [&]() { return Recv->LastUInt8; })) return FailCase(OutDetail, TEXT("uint8(max) 失败"));
		if (!TestRoundTrip(TEXT("DT.I16.Min"), TEXT("OnInt16"), static_cast<int16>(-32768), [&]() { return Recv->LastInt16; })) return FailCase(OutDetail, TEXT("int16(min) 失败"));
		if (!TestRoundTrip(TEXT("DT.U16.Max"), TEXT("OnUInt16"), static_cast<uint16>(65535), [&]() { return Recv->LastUInt16; })) return FailCase(OutDetail, TEXT("uint16(max) 失败"));
		if (!TestRoundTrip(TEXT("DT.I32.Min"), TEXT("OnInt32"), INT32_MIN, [&]() { return Recv->LastInt32; })) return FailCase(OutDetail, TEXT("int32(min) 失败"));
		if (!TestRoundTrip(TEXT("DT.I32.Max"), TEXT("OnInt32"), INT32_MAX, [&]() { return Recv->LastInt32; })) return FailCase(OutDetail, TEXT("int32(max) 失败"));
		if (!TestRoundTrip(TEXT("DT.U32.Max"), TEXT("OnUInt32"), UINT32_MAX, [&]() { return Recv->LastUInt32; })) return FailCase(OutDetail, TEXT("uint32(max) 失败"));
		if (!TestRoundTrip(TEXT("DT.I64.Min"), TEXT("OnInt64"), INT64_MIN, [&]() { return Recv->LastInt64; })) return FailCase(OutDetail, TEXT("int64(min) 失败"));
		if (!TestRoundTrip(TEXT("DT.U64.Max"), TEXT("OnUInt64"), UINT64_MAX, [&]() { return Recv->LastUInt64; })) return FailCase(OutDetail, TEXT("uint64(max) 失败"));

		// float & double 边界
		for (float F : TArray<float>{ 0.0f, -FLT_MAX, FLT_MAX, FLT_MIN, FLT_EPSILON, -3.1415926f })
		{
			if (!TestRoundTrip(TEXT("DT.Float"), TEXT("OnFloat"), F, [&]() { return Recv->LastFloat; }))
			{
				return FailCase(OutDetail, TEXT("float 边界值传输失败"));
			}
		}
		for (double D : TArray<double>{ 0.0, -DBL_MAX, DBL_MAX, DBL_MIN, 3.141592653589793 })
		{
			if (!TestRoundTrip(TEXT("DT.Double"), TEXT("OnDouble"), D, [&]() { return Recv->LastDouble; }))
			{
				return FailCase(OutDetail, TEXT("double 边界值传输失败"));
			}
		}

		OutDetail = TEXT("bool/int8/uint8/int16/uint16/int32/uint32/int64/uint64/float/double 全部极值往返通过");
		return true;
	});

	RunCase(Cat, TEXT("2.2 字符串与 GameplayTag（空串/Unicode/Emoji/长串/Tag 事件）"), [&](FString& OutDetail) -> bool
	{
		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);

		Manager->AddListenerFunction(FEventId(TEXT("DT.Str")), Recv, TEXT("OnString"));
		FString LambdaStr;
		Manager->AddLambdaListener(FEventId(TEXT("DT.Str")), Recv, [&](const FString& S) { LambdaStr = S; });

		const TArray<FString> Strings = {
			TEXT(""),
			TEXT("ASCII_123456"),
			TEXT("中文多行\n第二行\t符号!@#$%^&*()"),
			TEXT("Unicode_🌍_Привет_日本語"),
			FString::ChrN(2048, TEXT('K'))
		};
		for (const FString& S : Strings)
		{
			Manager->SendEvent(FEventId(TEXT("DT.Str")), WorldCtx, false, S);
			if (Recv->LastString != S || LambdaStr != S)
			{
				return FailCase(OutDetail, TEXT("FString 传输数据不一致"));
			}
		}

		Manager->AddListenerFunction(FEventId(TEXT("DT.Name")), Recv, TEXT("OnName"));
		for (const FName& N : TArray<FName>{ NAME_None, FName(TEXT("Dot.Separated.Name")), FName(TEXT("MixedCase_99")) })
		{
			Manager->SendEvent(FEventId(TEXT("DT.Name")), WorldCtx, false, N);
			if (Recv->LastName != N)
			{
				return FailCase(OutDetail, TEXT("FName 传输数据不一致"));
			}
		}

		Manager->AddListenerFunction(FEventId(TEXT("DT.Text")), Recv, TEXT("OnText"));
		for (const FText& T : TArray<FText>{ FText::GetEmpty(), FText::FromString(TEXT("中文文本")), FText::AsPercent(0.85f) })
		{
			Manager->SendEvent(FEventId(TEXT("DT.Text")), WorldCtx, false, T);
			if (Recv->LastText.ToString() != T.ToString())
			{
				return FailCase(OutDetail, TEXT("FText 传输数据不一致"));
			}
		}

		// FGameplayTag 作为载荷 + 作为 EventId
		Manager->AddListenerFunction(FEventId(TAG_GESTest_Cpp_TagEvent), Recv, TEXT("OnGameplayTag"));
		FGameplayTag LambdaTag;
		Manager->AddLambdaListener(FEventId(TEXT("GESTest.Cpp.TagEvent")), Recv, [&](const FGameplayTag& InTag) { LambdaTag = InTag; });

		const FGameplayTag PayloadTag = TAG_GESTest_Payload_Alpha.GetTag();
		Manager->SendEvent(FEventId(TAG_GESTest_Cpp_TagEvent), WorldCtx, false, PayloadTag);
		if (Recv->LastGameplayTag != PayloadTag || LambdaTag != PayloadTag)
		{
			return FailCase(OutDetail, TEXT("FGameplayTag 载荷或 String<->Tag 事件名互通失败"));
		}

		OutDetail = TEXT("FString(含2048长串/Unicode)、FName、FText 与 FGameplayTag(载荷+EventId) 全部通过");
		return true;
	});

	RunCase(Cat, TEXT("2.3 全部数学与引擎基础结构体（Vector/2D/4D/Rotator/Quat/Transform/Color/Guid）"), [&](FString& OutDetail) -> bool
	{
		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);

		const FVector V(123.45, -678.9, 42.125);
		const FVector2D V2(-99.5, 88.25);
		const FVector4 V4(1.0, -2.0, 3.5, 4.75);
		const FRotator Rot(30.0, -120.5, 45.25);
		const FQuat Quat = Rot.Quaternion();
		const FTransform Trans(Quat, V, FVector(1.5, 2.0, 0.5));
		const FColor Col(12, 34, 56, 200);
		const FLinearColor LCol(0.1f, 0.25f, 0.75f, 0.9f);
		const FGuid Guid = FGuid::NewGuid();

		Manager->AddListenerFunction(FEventId(TEXT("DT.Vec")), Recv, TEXT("OnVector"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.Vec2")), Recv, TEXT("OnVector2D"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.Vec4")), Recv, TEXT("OnVector4"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.Rot")), Recv, TEXT("OnRotator"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.Quat")), Recv, TEXT("OnQuat"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.Trans")), Recv, TEXT("OnTransform"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.Col")), Recv, TEXT("OnColor"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.LCol")), Recv, TEXT("OnLinearColor"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.Guid")), Recv, TEXT("OnGuid"));

		FTransform LambdaTrans;
		Manager->AddLambdaListener(FEventId(TEXT("DT.Trans")), Recv, [&](const FTransform& T) { LambdaTrans = T; });

		Manager->SendEvent(FEventId(TEXT("DT.Vec")), WorldCtx, false, V);
		Manager->SendEvent(FEventId(TEXT("DT.Vec2")), WorldCtx, false, V2);
		Manager->SendEvent(FEventId(TEXT("DT.Vec4")), WorldCtx, false, V4);
		Manager->SendEvent(FEventId(TEXT("DT.Rot")), WorldCtx, false, Rot);
		Manager->SendEvent(FEventId(TEXT("DT.Quat")), WorldCtx, false, Quat);
		Manager->SendEvent(FEventId(TEXT("DT.Trans")), WorldCtx, false, Trans);
		Manager->SendEvent(FEventId(TEXT("DT.Col")), WorldCtx, false, Col);
		Manager->SendEvent(FEventId(TEXT("DT.LCol")), WorldCtx, false, LCol);
		Manager->SendEvent(FEventId(TEXT("DT.Guid")), WorldCtx, false, Guid);

		if (!Recv->LastVector.Equals(V, 1e-4)) return FailCase(OutDetail, TEXT("FVector 不匹配"));
		if (!Recv->LastVector2D.Equals(V2, 1e-4)) return FailCase(OutDetail, TEXT("FVector2D 不匹配"));
		if (!Recv->LastVector4.Equals(V4, 1e-4)) return FailCase(OutDetail, TEXT("FVector4 不匹配"));
		if (!Recv->LastRotator.Equals(Rot, 1e-4)) return FailCase(OutDetail, TEXT("FRotator 不匹配"));
		if (!Recv->LastQuat.Equals(Quat, 1e-4)) return FailCase(OutDetail, TEXT("FQuat 不匹配"));
		if (!Recv->LastTransform.Equals(Trans, 1e-4) || !LambdaTrans.Equals(Trans, 1e-4)) return FailCase(OutDetail, TEXT("FTransform 不匹配"));
		if (Recv->LastColor != Col) return FailCase(OutDetail, TEXT("FColor 不匹配"));
		if (!Recv->LastLinearColor.Equals(LCol, 1e-4f)) return FailCase(OutDetail, TEXT("FLinearColor 不匹配"));
		if (Recv->LastGuid != Guid) return FailCase(OutDetail, TEXT("FGuid 不匹配"));

		OutDetail = TEXT("全部 9 种数学与基础结构体（Vector/2D/4D/Rotator/Quat/Transform/Color/LinearColor/Guid）通过");
		return true;
	});

	RunCase(Cat, TEXT("2.4 全宽度枚举（8/16/32/64 位、边界枚举与 TEnumAsByte）"), [&](FString& OutDetail) -> bool
	{
		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);

		Manager->AddListenerFunction(FEventId(TEXT("DT.EBP")), Recv, TEXT("OnTestEnum"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.ELegacy")), Recv, TEXT("OnLegacyEnum"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.EBound")), Recv, TEXT("OnBoundaryEnum"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.E8")), Recv, TEXT("OnNonBPEnum8"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.E16")), Recv, TEXT("OnNonBPEnum16"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.E32")), Recv, TEXT("OnNonBPEnum32"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.E64")), Recv, TEXT("OnNonBPEnum64"));

		EGESNonBPEnum64 LambdaE64 = EGESNonBPEnum64::V0;
		Manager->AddLambdaListener(FEventId(TEXT("DT.E64")), Recv, [&](EGESNonBPEnum64 E) { LambdaE64 = E; });

		Manager->SendEvent(FEventId(TEXT("DT.EBP")), WorldCtx, false, EGESTestEnum::Epsilon);
		Manager->SendEvent(FEventId(TEXT("DT.ELegacy")), WorldCtx, false, static_cast<uint8>(EGESLegacyEnum::Third));
		Manager->SendEvent(FEventId(TEXT("DT.EBound")), WorldCtx, false, EGESBoundaryEnum::MaxValue);
		Manager->SendEvent(FEventId(TEXT("DT.E8")), WorldCtx, false, EGESNonBPEnum8::V2);
		Manager->SendEvent(FEventId(TEXT("DT.E16")), WorldCtx, false, EGESNonBPEnum16::V2);
		Manager->SendEvent(FEventId(TEXT("DT.E32")), WorldCtx, false, EGESNonBPEnum32::V2);
		Manager->SendEvent(FEventId(TEXT("DT.E64")), WorldCtx, false, EGESNonBPEnum64::V2);

		if (Recv->LastTestEnum != EGESTestEnum::Epsilon) return FailCase(OutDetail, TEXT("EGESTestEnum 失败"));
		if (Recv->LastLegacyEnum != EGESLegacyEnum::Third) return FailCase(OutDetail, TEXT("TEnumAsByte<EGESLegacyEnum> 失败"));
		if (Recv->LastBoundaryEnum != EGESBoundaryEnum::MaxValue) return FailCase(OutDetail, TEXT("EGESBoundaryEnum(255) 失败"));
		if (Recv->LastNonBPEnum8 != EGESNonBPEnum8::V2) return FailCase(OutDetail, TEXT("uint8 枚举失败"));
		if (Recv->LastNonBPEnum16 != EGESNonBPEnum16::V2) return FailCase(OutDetail, TEXT("uint16 枚举失败"));
		if (Recv->LastNonBPEnum32 != EGESNonBPEnum32::V2) return FailCase(OutDetail, TEXT("uint32 枚举失败"));
		if (Recv->LastNonBPEnum64 != EGESNonBPEnum64::V2 || LambdaE64 != EGESNonBPEnum64::V2) return FailCase(OutDetail, TEXT("uint64 枚举失败"));

		OutDetail = TEXT("BlueprintType/TEnumAsByte/Boundary/8/16/32/64位全部枚举往返通过");
		return true;
	});

	RunCase(Cat, TEXT("2.5 自定义结构体与对象/类/软引用传输"), [&](FString& OutDetail) -> bool
	{
		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);

		const FGESSimpleStruct Simple(99, TEXT("SimplePayload"), true);
		const FGESComplexStruct Complex = MakeSampleComplexStruct(7, TEXT("ComplexPayload"));
		FGESNestedStruct Nested;
		Nested.SimpleItem = Simple;
		Nested.ComplexItem = Complex;
		Nested.StructArray = { FGESSimpleStruct(1, TEXT("A"), true), FGESSimpleStruct(2, TEXT("B"), false) };
		Nested.Tag = TAG_GESTest_Payload_Beta;

		Manager->AddListenerFunction(FEventId(TEXT("DT.SimpleS")), Recv, TEXT("OnSimpleStruct"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.ComplexS")), Recv, TEXT("OnComplexStruct"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.NestedS")), Recv, TEXT("OnNestedStruct"));

		FGESNestedStruct LambdaNested;
		Manager->AddLambdaListener(FEventId(TEXT("DT.NestedS")), Recv, [&](const FGESNestedStruct& N) { LambdaNested = N; });

		Manager->SendEvent(FEventId(TEXT("DT.SimpleS")), WorldCtx, false, Simple);
		Manager->SendEvent(FEventId(TEXT("DT.ComplexS")), WorldCtx, false, Complex);
		Manager->SendEvent(FEventId(TEXT("DT.NestedS")), WorldCtx, false, Nested);

		if (Recv->LastSimpleStruct != Simple) return FailCase(OutDetail, TEXT("FGESSimpleStruct 不匹配"));
		if (Recv->LastComplexStruct != Complex) return FailCase(OutDetail, TEXT("FGESComplexStruct 不匹配"));
		if (!(Recv->LastNestedStruct == Nested) || !(LambdaNested == Nested)) return FailCase(OutDetail, TEXT("FGESNestedStruct 不匹配"));

		// UClass / TSoftObjectPtr / TSoftClassPtr 通过反射上下文派发至 UFunction
		UGESBPDelegateModeTestBase* PropHolder = NewObject<UGESBPDelegateModeTestBase>(this);
		PropHolder->PrepareDefaultInputsAndResetOutputs();

		Manager->AddListenerFunction(FEventId(TEXT("DT.SoftObj")), Recv, TEXT("OnSoftObject"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.SoftCls")), Recv, TEXT("OnSoftClass"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.Cls")), Recv, TEXT("OnClass"));

		FProperty* SoftObjProp = PropHolder->GetClass()->FindPropertyByName(TEXT("InSoftObject"));
		FProperty* SoftClsProp = PropHolder->GetClass()->FindPropertyByName(TEXT("InSoftClass"));

		FEventContext CtxSoftObj(FEventContextBase(TEXT("DT.SoftObj"), WorldCtx, false));
		CtxSoftObj.AddPropertyContext(SoftObjProp, SoftObjProp->ContainerPtrToValuePtr<void>(PropHolder));
		Manager->SendEvent(CtxSoftObj);

		FEventContext CtxSoftCls(FEventContextBase(TEXT("DT.SoftCls"), WorldCtx, false));
		CtxSoftCls.AddPropertyContext(SoftClsProp, SoftClsProp->ContainerPtrToValuePtr<void>(PropHolder));
		Manager->SendEvent(CtxSoftCls);

		FProperty* ClsProp = PropHolder->GetClass()->FindPropertyByName(TEXT("InClass"));
		FEventContext CtxCls(FEventContextBase(TEXT("DT.Cls"), WorldCtx, false));
		CtxCls.AddPropertyContext(ClsProp, ClsProp->ContainerPtrToValuePtr<void>(PropHolder));
		Manager->SendEvent(CtxCls);

		if (Recv->LastSoftObject != PropHolder->InSoftObject) return FailCase(OutDetail, TEXT("TSoftObjectPtr 传输不匹配"));
		if (Recv->LastSoftClass != PropHolder->InSoftClass) return FailCase(OutDetail, TEXT("TSoftClassPtr 传输不匹配"));
		if (Recv->LastClass != PropHolder->InClass) return FailCase(OutDetail, TEXT("UClass 传输不匹配"));

		OutDetail = TEXT("Simple/Complex/Nested 结构体及 UClass/SoftObject/SoftClass 全部通过");
		return true;
	});

	RunCase(Cat, TEXT("2.6 容器全覆盖（空/常规/千元素 Array、Set、Map 及嵌套 C++ 容器）"), [&](FString& OutDetail) -> bool
	{
		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);

		Manager->AddListenerFunction(FEventId(TEXT("DT.IntArr")), Recv, TEXT("OnIntArray"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.StrArr")), Recv, TEXT("OnStringArray"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.StructArr")), Recv, TEXT("OnStructArray"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.EnumArr")), Recv, TEXT("OnEnumArray"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.IntSet")), Recv, TEXT("OnIntSet"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.StrSet")), Recv, TEXT("OnStringSet"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.StrIntMap")), Recv, TEXT("OnStringIntMap"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.IntFloatMap")), Recv, TEXT("OnIntFloatMap"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.StrStructMap")), Recv, TEXT("OnStringStructMap"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.IntObjMap")), Recv, TEXT("OnIntObjectMap"));

		// 空容器与千元素大数组
		TArray<int32> EmptyArr;
		Manager->SendEvent(FEventId(TEXT("DT.IntArr")), WorldCtx, false, EmptyArr);
		if (Recv->LastIntArray.Num() != 0) return FailCase(OutDetail, TEXT("空数组应为空"));

		TArray<int32> LargeArr;
		LargeArr.Reserve(1000);
		for (int32 i = 0; i < 1000; ++i) { LargeArr.Add(i * 7 - 500); }
		Manager->SendEvent(FEventId(TEXT("DT.IntArr")), WorldCtx, false, LargeArr);
		if (Recv->LastIntArray != LargeArr) return FailCase(OutDetail, TEXT("1000 元素 TArray<int32> 不匹配"));

		const TArray<FString> StrArr = { TEXT(""), TEXT("One"), TEXT("中文") };
		const TArray<FGESSimpleStruct> StructArr = { FGESSimpleStruct(1, TEXT("A"), true), FGESSimpleStruct(2, TEXT("B"), false) };
		const TArray<EGESTestEnum> EnumArr = { EGESTestEnum::Alpha, EGESTestEnum::Gamma, EGESTestEnum::Epsilon };
		const TSet<int32> IntSet = { -10, 0, 42, 999 };
		const TSet<FString> StrSet = { TEXT("Alpha"), TEXT("Beta"), TEXT("中文集合") };
		const TMap<FString, int32> StrIntMap = { { TEXT("K1"), 11 }, { TEXT("K2"), -22 }, { TEXT("键3"), 33 } };
		const TMap<int32, float> IntFloatMap = { { 1, 1.25f }, { 2, -3.5f } };
		const TMap<FString, FGESSimpleStruct> StrStructMap = { { TEXT("S1"), FGESSimpleStruct(5, TEXT("Five"), true) } };

		UGESTestObject* MapObj = NewObject<UGESTestObject>(this);
		MapObj->ObjectId = 321;
		TMap<int32, UGESTestObject*> IntObjMap = { { 9, MapObj } };

		Manager->SendEvent(FEventId(TEXT("DT.StrArr")), WorldCtx, false, StrArr);
		Manager->SendEvent(FEventId(TEXT("DT.StructArr")), WorldCtx, false, StructArr);
		Manager->SendEvent(FEventId(TEXT("DT.EnumArr")), WorldCtx, false, EnumArr);
		Manager->SendEvent(FEventId(TEXT("DT.IntSet")), WorldCtx, false, IntSet);
		Manager->SendEvent(FEventId(TEXT("DT.StrSet")), WorldCtx, false, StrSet);
		Manager->SendEvent(FEventId(TEXT("DT.StrIntMap")), WorldCtx, false, StrIntMap);
		Manager->SendEvent(FEventId(TEXT("DT.IntFloatMap")), WorldCtx, false, IntFloatMap);
		Manager->SendEvent(FEventId(TEXT("DT.StrStructMap")), WorldCtx, false, StrStructMap);
		Manager->SendEvent(FEventId(TEXT("DT.IntObjMap")), WorldCtx, false, IntObjMap);

		if (Recv->LastStringArray != StrArr) return FailCase(OutDetail, TEXT("TArray<FString> 不匹配"));
		if (Recv->LastStructArray != StructArr) return FailCase(OutDetail, TEXT("TArray<Struct> 不匹配"));
		if (Recv->LastEnumArray != EnumArr) return FailCase(OutDetail, TEXT("TArray<Enum> 不匹配"));
		if (!SetsEqual(Recv->LastIntSet, IntSet)) return FailCase(OutDetail, TEXT("TSet<int32> 不匹配"));
		if (!SetsEqual(Recv->LastStringSet, StrSet)) return FailCase(OutDetail, TEXT("TSet<FString> 不匹配"));
		if (!MapsEqual(Recv->LastStringIntMap, StrIntMap)) return FailCase(OutDetail, TEXT("TMap<FString,int32> 不匹配"));
		if (!FloatMapsEqual(Recv->LastIntFloatMap, IntFloatMap)) return FailCase(OutDetail, TEXT("TMap<int32,float> 不匹配"));
		if (!MapsEqual(Recv->LastStringStructMap, StrStructMap)) return FailCase(OutDetail, TEXT("TMap<FString,Struct> 不匹配"));
		if (Recv->LastIntObjectMap.Num() != 1 || Recv->LastIntObjectMap.FindRef(9).Get() != MapObj) return FailCase(OutDetail, TEXT("TMap<int32,UObject*> 不匹配"));

		// C++ 嵌套容器（通过 Lambda 与递归动态 FProperty 创建）
		const FEventId EvNestedArr(TEXT("DT.NestedArr"));
		TArray<TArray<int32>> SentNestedArr = { { 1, 2 }, {}, { 3, 4, 5 } };
		TArray<TArray<int32>> GotNestedArr;
		Manager->AddLambdaListener(EvNestedArr, Recv, [&](const TArray<TArray<int32>>& V) { GotNestedArr = V; });
		Manager->SendEvent(EvNestedArr, WorldCtx, false, SentNestedArr);
		if (GotNestedArr != SentNestedArr) return FailCase(OutDetail, TEXT("TArray<TArray<int32>> 嵌套数组不匹配"));

		const FEventId EvNestedMap(TEXT("DT.NestedMap"));
		TMap<FString, TArray<float>> SentNestedMap = { { TEXT("A"), { 1.0f, 2.5f } }, { TEXT("B"), { -3.0f } } };
		TMap<FString, TArray<float>> GotNestedMap;
		Manager->AddLambdaListener(EvNestedMap, Recv, [&](const TMap<FString, TArray<float>>& V) { GotNestedMap = V; });
		Manager->SendEvent(EvNestedMap, WorldCtx, false, SentNestedMap);
		if (GotNestedMap.Num() != 2 || GotNestedMap[TEXT("A")] != SentNestedMap[TEXT("A")]) return FailCase(OutDetail, TEXT("TMap<FString,TArray<float>> 嵌套映射不匹配"));

		OutDetail = TEXT("空/千元素 Array、Set、Map 及 TArray<TArray>/TMap<K,TArray> 嵌套容器全部通过");
		return true;
	});

	RunCase(Cat, TEXT("2.7 0~8 多参数与 FEventPropertyDelegate 绑定"), [&](FString& OutDetail) -> bool
	{
		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);

		Manager->AddListenerFunction(FEventId(TEXT("DT.MP0")), Recv, TEXT("OnNoParam"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.MP2")), Recv, TEXT("OnTwoParam"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.MP3")), Recv, TEXT("OnThreeParam"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.MP4")), Recv, TEXT("OnFourParam"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.MP5")), Recv, TEXT("OnFiveParam"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.MP6")), Recv, TEXT("OnSixParam"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.MP7")), Recv, TEXT("OnSevenParam"));
		Manager->AddListenerFunction(FEventId(TEXT("DT.MP8")), Recv, TEXT("OnEightParam"));

		const FGESSimpleStruct S8(88, TEXT("P8"), true);
		const FVector V8(7.0, 8.0, 9.0);
		int32 Lambda8Int = 0;
		FGESSimpleStruct Lambda8Struct;
		Manager->AddLambdaListener(FEventId(TEXT("DT.MP8")), Recv, [&](bool, int32 P1, int64, double, const FString&, const FName&, const FVector&, const FGESSimpleStruct& P7)
		{
			Lambda8Int = P1;
			Lambda8Struct = P7;
		});

		Manager->SendEvent(FEventId(TEXT("DT.MP0")), WorldCtx, false);
		Manager->SendEvent(FEventId(TEXT("DT.MP2")), WorldCtx, false, 22, FString(TEXT("Two")));
		Manager->SendEvent(FEventId(TEXT("DT.MP3")), WorldCtx, false, 33, FString(TEXT("Three")), true);
		Manager->SendEvent(FEventId(TEXT("DT.MP4")), WorldCtx, false, true, 44, 4.5f, FString(TEXT("Four")));
		Manager->SendEvent(FEventId(TEXT("DT.MP5")), WorldCtx, false, true, 55, 5.5f, FString(TEXT("Five")), FName(TEXT("N5")));
		Manager->SendEvent(FEventId(TEXT("DT.MP6")), WorldCtx, false, true, 66, 6.5f, FString(TEXT("Six")), FName(TEXT("N6")), FVector(1.0, 2.0, 3.0));
		Manager->SendEvent(FEventId(TEXT("DT.MP7")), WorldCtx, false, true, 77, 7.5f, FString(TEXT("Seven")), FName(TEXT("N7")), FVector(4.0, 5.0, 6.0), EGESTestEnum::Delta);
		Manager->SendEvent(FEventId(TEXT("DT.MP8")), WorldCtx, false, true, 88, 8888888888LL, 8.888, FString(TEXT("Eight")), FName(TEXT("N8")), V8, S8);

		if (Recv->ReceivedCount != 8 || Recv->LastInt32 != 88 || Recv->LastInt64 != 8888888888LL ||
		    Recv->LastSimpleStruct != S8 || Lambda8Int != 88 || Lambda8Struct != S8)
		{
			return FailCase(OutDetail, TEXT("0~8 多参数 UFunction/Lambda 传输存在不匹配"));
		}

		// FEventPropertyDelegate 直接绑定
		FListenerContext DelListener;
		DelListener.Receiver = Recv;
		DelListener.PropertyDelegate.BindUFunction(Recv, TEXT("OnPropertyDelegate"));
		Manager->AddListener(FEventId(TEXT("DT.PropDel")), DelListener);
		Manager->SendEvent(FEventId(TEXT("DT.PropDel")), WorldCtx, false, 512, FString(TEXT("DelegatePayload")));
		if (Recv->LastDelegateParamCount != 2 || Recv->LastDelegateFirstInt != 512 || Recv->LastDelegateSecondString != TEXT("DelegatePayload"))
		{
			return FailCase(OutDetail, TEXT("FEventPropertyDelegate 回调接收数据异常"));
		}

		OutDetail = TEXT("0~8 多参数（UFunction + Lambda）与 FEventPropertyDelegate 直接绑定均通过");
		return true;
	});
}

// ============================================================================
// Suite 3: C++ 并发与性能
// ============================================================================
void UGESTestRunner::RunCppConcurrencySuite()
{
	const FString Cat = TEXT("C++ 并发与性能");
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	UObject* WorldCtx = GetEffectiveWorldContext();

	RunCase(Cat, TEXT("3.1 多线程并发 SendEvent（4 线程 x 100 事件精确计数）"), [&](FString& OutDetail) -> bool
	{
		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);
		const FEventId Ev(TEXT("Perf.MT.Send"));
		std::atomic<int32> HitCount{ 0 };
		Manager->AddLambdaListener(Ev, Recv, [&](int32) { HitCount.fetch_add(1); });

		constexpr int32 Threads = 4;
		constexpr int32 PerThread = 100;
		TArray<TFuture<void>> Futures;
		for (int32 t = 0; t < Threads; ++t)
		{
			Futures.Add(Async(EAsyncExecution::Thread, [&, t]()
			{
				for (int32 i = 0; i < PerThread; ++i)
				{
					Manager->SendEvent(Ev, WorldCtx, false, t * 1000 + i);
				}
			}));
		}
		for (TFuture<void>& F : Futures) { F.Wait(); }

		const int32 Expected = Threads * PerThread;
		if (HitCount.load() != Expected)
		{
			return FailCase(OutDetail, FString::Printf(TEXT("期望精确接收 %d，实际 %d"), Expected, HitCount.load()));
		}

		OutDetail = FString::Printf(TEXT("4 线程并发派发共 %d 次事件，100%% 精确送达"), Expected);
		return true;
	});

	RunCase(Cat, TEXT("3.2 多线程并发增删监听器与派发"), [&](FString& OutDetail) -> bool
	{
		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);
		const FEventId Ev(TEXT("Perf.MT.Churn"));
		std::atomic<int32> TotalHits{ 0 };

		constexpr int32 Threads = 8;
		constexpr int32 Iterations = 20;
		TArray<TFuture<void>> Futures;
		for (int32 t = 0; t < Threads; ++t)
		{
			Futures.Add(Async(EAsyncExecution::Thread, [&]()
			{
				for (int32 i = 0; i < Iterations; ++i)
				{
					const FString Id = Manager->AddLambdaListener(Ev, Recv, [&](int32) { TotalHits.fetch_add(1); });
					Manager->SendEvent(Ev, WorldCtx, false, i);
					Manager->RemoveLambdaListener(Ev, Id);
				}
			}));
		}
		for (TFuture<void>& F : Futures) { F.Wait(); }

		if (Manager->GetEventListenerCount(Ev) != 0)
		{
			return FailCase(OutDetail, FString::Printf(TEXT("并发结束残留监听数=%d"), Manager->GetEventListenerCount(Ev)));
		}

		OutDetail = FString::Printf(TEXT("8 线程并发增删发完毕，累计触发 %d 次，最终无残留"), TotalHits.load());
		return true;
	});

	RunCase(Cat, TEXT("3.3 万次事件压力与单次延迟基准"), [&](FString& OutDetail) -> bool
	{
		UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);
		const FEventId Ev(TEXT("Perf.Stress"));
		int32 Count = 0;
		Manager->AddLambdaListener(Ev, Recv, [&](int32) { Count++; });

		constexpr int32 TotalIter = 10000;
		const double Start = FPlatformTime::Seconds();
		for (int32 i = 0; i < TotalIter; ++i)
		{
			Manager->SendEvent(Ev, WorldCtx, false, i);
		}
		const double ElapsedMs = (FPlatformTime::Seconds() - Start) * 1000.0;
		const double AvgMs = ElapsedMs / TotalIter;

		if (Count != TotalIter)
		{
			return FailCase(OutDetail, FString::Printf(TEXT("期望 10000，实际 %d"), Count));
		}
		// 单次同步派发应远低于 1ms（打包/编辑器开发版下均要求宽松且可验证的上限）
		if (AvgMs >= 1.0)
		{
			return FailCase(OutDetail, FString::Printf(TEXT("单次耗时 %.4f ms 超过 1.0 ms 阈值"), AvgMs));
		}

		OutDetail = FString::Printf(TEXT("10000 次事件全部送达，总耗时 %.2f ms，单次均值 %.5f ms"), ElapsedMs, AvgMs);
		return true;
	});
}

// ============================================================================
// Suite 4: 蓝图 FunctionName 模式（执行已编译保存的 BP_EventTest_FuncMode）
// ============================================================================
void UGESTestRunner::RunBPFuncModeSuite()
{
	const FString Cat = TEXT("蓝图 FunctionName 模式");

	if (!FuncModeBPClass)
	{
		RunCase(Cat, TEXT("4.0 蓝图资产加载检查"), [&](FString& OutDetail) -> bool
		{
			return FailCase(OutDetail, TEXT("BP_EventTest_FuncMode 未配置或加载失败"));
		});
		return;
	}

	RunCase(Cat, TEXT("4.1 蓝图 FunctionName 0~8 参数、String & Tag 收发与字面量展开"), [&](FString& OutDetail) -> bool
	{
		UGESBPFuncModeTestBase* BP = NewObject<UGESBPFuncModeTestBase>(this, FuncModeBPClass);
		BP->ResetState();
		BP->BP_RegisterAllListeners();
		BP->BP_SendAllFuncEvents();

		if (BP->NoParamCount != 1) return FailCase(OutDetail, FString::Printf(TEXT("0参数回调计数错误=%d"), BP->NoParamCount));
		if (BP->TagEventCount != 1 || BP->OutTagInt != BP->InTagInt) return FailCase(OutDetail, TEXT("TagBased 事件收发不匹配"));
		if (BP->Param2Count != 1 || BP->OutParam2Int != 222 || BP->OutParam2Str != TEXT("BP_Param2")) return FailCase(OutDetail, TEXT("2参数事件不匹配"));
		if (BP->Param3Count != 1 || !BP->bOutParam3Bool || BP->OutParam3Int != 333 || !FMath::IsNearlyEqual(BP->OutParam3Double, 3.75, 1e-4))
			return FailCase(OutDetail, TEXT("3参数事件不匹配"));
		if (BP->Param4Count != 1 || BP->Param5Count != 1 || BP->Param6Count != 1 || BP->Param7Count != 1)
			return FailCase(OutDetail, TEXT("4~7参数事件未全部触发"));
		if (BP->Param8Count != 1 || !BP->bOutP8Bool || BP->OutP8Int != 808 || BP->OutP8Int64 != 8000000008LL ||
		    !FMath::IsNearlyEqual(BP->OutP8Double, 8.125, 1e-4) || BP->OutP8Str != TEXT("Param8_Str") ||
		    BP->OutP8Name != FName(TEXT("Param8_Name")) || !BP->OutP8Vec.Equals(BP->InVec, 1e-3) || BP->OutP8Struct != BP->InSimpleStruct)
		{
			return FailCase(OutDetail, TEXT("8参数事件接收值不匹配"));
		}

		if (BP->AllLiteralsCount != 1 || !BP->bOutLitBool || BP->OutLitByte != 77 || BP->OutLitEnum != EGESTestEnum::Gamma ||
		    BP->OutLitInt != 1234 || BP->OutLitInt64 != 5678901234LL || !FMath::IsNearlyEqual(BP->OutLitDouble, 9.5, 1e-4) ||
		    BP->OutLitName != FName(TEXT("LitName")) || BP->OutLitStr != TEXT("LitString"))
		{
			return FailCase(OutDetail, TEXT("未连线字面量（MakeLiteral* / EnumLiteral）展开值不匹配"));
		}

		BP->BP_RemoveAllListeners();
		OutDetail = TEXT("0~8 参数（SendEvent_NoParam / SendEventParam1~8）、Tag 与 8 种未连线字面量全部通过");
		return true;
	});

	RunCase(Cat, TEXT("4.2 蓝图 HasEvent / GetEventListenerCount / RemoveListener / RemoveAll"), [&](FString& OutDetail) -> bool
	{
		UGESBPFuncModeTestBase* BP = NewObject<UGESBPFuncModeTestBase>(this, FuncModeBPClass);
		BP->ResetState();
		BP->BP_RegisterAllListeners();
		BP->BP_QueryEventState();

		if (!BP->bOutHasStringEvent || BP->OutStringListenerCount != 1 || !BP->bOutHasTagEvent || BP->OutTagListenerCount != 1)
		{
			return FailCase(OutDetail, TEXT("注册后 HasEvent 或 GetEventListenerCount 返回值异常"));
		}

		// 移除单个 String 事件监听，Tag 事件应保持存在
		BP->BP_RemoveSingleListener();
		BP->BP_QueryEventState();
		if (BP->bOutHasStringEvent || BP->OutStringListenerCount != 0 || !BP->bOutHasTagEvent || BP->OutTagListenerCount != 1)
		{
			return FailCase(OutDetail, TEXT("RemoveListener 后仅应移除目标事件，不应影响其他事件"));
		}

		// 移除接收者全部监听
		BP->BP_RemoveAllListeners();
		BP->BP_QueryEventState();
		if (BP->bOutHasStringEvent || BP->bOutHasTagEvent || BP->OutTagListenerCount != 0)
		{
			return FailCase(OutDetail, TEXT("RemoveAllListenersForReceiver 后所有事件应归零"));
		}

		OutDetail = TEXT("HasEvent、GetEventListenerCount、RemoveListener 与 RemoveAllListenersForReceiver 节点全部通过");
		return true;
	});

	RunCase(Cat, TEXT("4.3 蓝图 TagBased Pinned 事件与 UnpinEvent 节点"), [&](FString& OutDetail) -> bool
	{
		UGESBPFuncModeTestBase* Sender = NewObject<UGESBPFuncModeTestBase>(this, FuncModeBPClass);
		UGESBPFuncModeTestBase* LateA = NewObject<UGESBPFuncModeTestBase>(this, FuncModeBPClass);
		UGESBPFuncModeTestBase* LateB = NewObject<UGESBPFuncModeTestBase>(this, FuncModeBPClass);
		Sender->ResetState();
		LateA->ResetState();
		LateB->ResetState();

		Sender->BP_SendPinnedTagEvent();
		LateA->BP_RegisterLatePinnedTagListener();
		if (LateA->PinnedTagCount != 1 || LateA->OutPinnedTagText != Sender->InPinnedText)
		{
			return FailCase(OutDetail, TEXT("蓝图后注册监听者未收到 Pinned Tag 事件或内容不匹配"));
		}

		Sender->BP_UnpinTagEvent();
		LateB->BP_RegisterLatePinnedTagListener();
		if (LateB->PinnedTagCount != 0)
		{
			return FailCase(OutDetail, TEXT("蓝图 UnpinEvent 后新监听者不应被立即触发"));
		}

		LateA->BP_RemoveAllListeners();
		LateB->BP_RemoveAllListeners();
		OutDetail = TEXT("蓝图 TagBased Pinned 立即触发与 UnpinEvent 清除行为全部通过");
		return true;
	});
}

// ============================================================================
// Suite 5: 蓝图 Delegate 模式与全数据结构（执行已编译保存的 BP_EventTest_DelegateMode）
// ============================================================================
void UGESTestRunner::RunBPDelegateModeSuite()
{
	const FString Cat = TEXT("蓝图 Delegate 与全数据结构");

	if (!DelegateModeBPClass)
	{
		RunCase(Cat, TEXT("5.0 蓝图资产加载检查"), [&](FString& OutDetail) -> bool
		{
			return FailCase(OutDetail, TEXT("BP_EventTest_DelegateMode 未配置或加载失败"));
		});
		return;
	}

	UGESBPDelegateModeTestBase* BP = NewObject<UGESBPDelegateModeTestBase>(this, DelegateModeBPClass);
	BP->PrepareDefaultInputsAndResetOutputs();

	// 一次性完成注册与派发，再分项校验全部蓝图数据结构
	BP->BP_RegisterAllDelegateListeners();
	BP->BP_SendAllDelegateEvents();

	RunCase(Cat, TEXT("5.1 Delegate 基础数值与枚举（bool/byte/enum/int/int64/double）"), [&](FString& OutDetail) -> bool
	{
		if (BP->bOutBool != BP->bInBool) return FailCase(OutDetail, TEXT("bool 不匹配"));
		if (BP->OutByte != BP->InByte) return FailCase(OutDetail, TEXT("uint8 不匹配"));
		if (BP->OutEnum != BP->InEnum) return FailCase(OutDetail, TEXT("EGESTestEnum 不匹配"));
		if (BP->OutInt != BP->InInt) return FailCase(OutDetail, TEXT("int32 不匹配"));
		if (BP->OutInt64 != BP->InInt64) return FailCase(OutDetail, TEXT("int64 不匹配"));
		if (!FMath::IsNearlyEqual(BP->OutDouble, BP->InDouble, 1e-6)) return FailCase(OutDetail, TEXT("double 不匹配"));

		OutDetail = TEXT("bool/byte/EGESTestEnum/int32/int64/double 全部通过 Delegate Convert 链路");
		return true;
	});

	RunCase(Cat, TEXT("5.2 Delegate 字符串、GameplayTag 与全部数学结构体"), [&](FString& OutDetail) -> bool
	{
		if (BP->OutName != BP->InName) return FailCase(OutDetail, TEXT("FName 不匹配"));
		if (BP->OutString != BP->InString) return FailCase(OutDetail, TEXT("FString 不匹配"));
		if (BP->OutText.ToString() != BP->InText.ToString()) return FailCase(OutDetail, TEXT("FText 不匹配"));
		if (BP->OutTag != BP->InTag) return FailCase(OutDetail, TEXT("FGameplayTag 不匹配"));
		if (!BP->OutVector.Equals(BP->InVector, 1e-3)) return FailCase(OutDetail, TEXT("FVector 不匹配"));
		if (!BP->OutVector2D.Equals(BP->InVector2D, 1e-3)) return FailCase(OutDetail, TEXT("FVector2D 不匹配"));
		if (!BP->OutRotator.Equals(BP->InRotator, 1e-3)) return FailCase(OutDetail, TEXT("FRotator 不匹配"));
		if (!BP->OutTransform.Equals(BP->InTransform, 1e-3)) return FailCase(OutDetail, TEXT("FTransform 不匹配"));
		if (BP->OutColor != BP->InColor) return FailCase(OutDetail, TEXT("FColor 不匹配"));
		if (!BP->OutLinearColor.Equals(BP->InLinearColor, 1e-3f)) return FailCase(OutDetail, TEXT("FLinearColor 不匹配"));

		OutDetail = TEXT("FName/FString/FText/FGameplayTag/Vector/2D/Rotator/Transform/Color/LinearColor 全部通过");
		return true;
	});

	RunCase(Cat, TEXT("5.3 Delegate 结构体与蓝图自定义 UserDefinedStruct / UserDefinedEnum"), [&](FString& OutDetail) -> bool
	{
		if (BP->OutSimpleStruct != BP->InSimpleStruct) return FailCase(OutDetail, TEXT("FGESSimpleStruct 不匹配"));
		if (BP->OutComplexStruct != BP->InComplexStruct) return FailCase(OutDetail, TEXT("FGESComplexStruct 不匹配"));
		if (!(BP->OutNestedStruct == BP->InNestedStruct)) return FailCase(OutDetail, TEXT("FGESNestedStruct 不匹配"));

		FString PropErr;
		if (BP->UserStructCount != 1 || !CompareReflectedPropertyByName(BP, TEXT("InBPUserStruct"), TEXT("OutBPUserStruct"), PropErr))
		{
			return FailCase(OutDetail, FString::Printf(TEXT("蓝图 UserDefinedStruct 校验失败: %s"), *PropErr));
		}
		if (BP->UserEnumCount != 1 || !CompareReflectedPropertyByName(BP, TEXT("InBPUserEnum"), TEXT("OutBPUserEnum"), PropErr))
		{
			return FailCase(OutDetail, FString::Printf(TEXT("蓝图 UserDefinedEnum 校验失败: %s"), *PropErr));
		}

		OutDetail = TEXT("Simple/Complex/Nested C++ 结构体与蓝图 S_BPTestStruct / E_BPTestEnum 全部通过");
		return true;
	});

	RunCase(Cat, TEXT("5.4 Delegate 对象、类与软引用（Object/SoftObject/Class/SoftClass）"), [&](FString& OutDetail) -> bool
	{
		if (BP->OutObject != BP->InObject) return FailCase(OutDetail, TEXT("UObject* 不匹配"));
		if (BP->OutSoftObject != BP->InSoftObject) return FailCase(OutDetail, TEXT("TSoftObjectPtr 不匹配"));
		if (BP->OutClass != BP->InClass) return FailCase(OutDetail, TEXT("UClass* 不匹配"));
		if (BP->OutSoftClass != BP->InSoftClass) return FailCase(OutDetail, TEXT("TSoftClassPtr 不匹配"));

		OutDetail = TEXT("UObject*、TSoftObjectPtr、UClass* 与 TSoftClassPtr 全部通过");
		return true;
	});

	RunCase(Cat, TEXT("5.5 Delegate 容器（TArray / TSet / TMap）"), [&](FString& OutDetail) -> bool
	{
		if (BP->OutIntArray != BP->InIntArray) return FailCase(OutDetail, TEXT("TArray<int32> 不匹配"));
		if (BP->OutStringArray != BP->InStringArray) return FailCase(OutDetail, TEXT("TArray<FString> 不匹配"));
		if (BP->OutStructArray != BP->InStructArray) return FailCase(OutDetail, TEXT("TArray<Struct> 不匹配"));
		if (!SetsEqual(BP->OutIntSet, BP->InIntSet)) return FailCase(OutDetail, TEXT("TSet<int32> 不匹配"));
		if (!SetsEqual(BP->OutStringSet, BP->InStringSet)) return FailCase(OutDetail, TEXT("TSet<FString> 不匹配"));
		if (!MapsEqual(BP->OutStringIntMap, BP->InStringIntMap)) return FailCase(OutDetail, TEXT("TMap<FString,int32> 不匹配"));
		if (!MapsEqual(BP->OutStringStructMap, BP->InStringStructMap)) return FailCase(OutDetail, TEXT("TMap<FString,Struct> 不匹配"));

		OutDetail = TEXT("ConvertArrayType / ConvertSetType / ConvertMapType（含结构体容器）全部通过");
		return true;
	});

	RunCase(Cat, TEXT("5.6 Delegate 0/3/8 多参数、TagBased 与 Pinned/Unpin"), [&](FString& OutDetail) -> bool
	{
		if (BP->NoParamDelegateCount != 1) return FailCase(OutDetail, TEXT("0参数 Delegate 未触发"));
		if (BP->Multi3Count != 1 || BP->OutMulti3Int != BP->InInt || BP->OutMulti3Str != BP->InString || BP->OutMulti3Struct != BP->InSimpleStruct)
		{
			return FailCase(OutDetail, TEXT("3参数 Delegate 数据不匹配"));
		}
		if (BP->Multi8Count != 1 || BP->bOutM8Bool != BP->bInBool || BP->OutM8Byte != BP->InByte || BP->OutM8Int != BP->InInt ||
		    BP->OutM8Int64 != BP->InInt64 || !FMath::IsNearlyEqual(BP->OutM8Double, BP->InDouble, 1e-6) ||
		    BP->OutM8Str != BP->InString || !BP->OutM8Vec.Equals(BP->InVector, 1e-3) || BP->OutM8Struct != BP->InSimpleStruct)
		{
			return FailCase(OutDetail, TEXT("8参数 Delegate 数据不匹配"));
		}
		if (BP->TagDelegateCount != 1 || BP->OutTagDelStr != BP->InString || BP->OutTagDelInt != BP->InInt)
		{
			return FailCase(OutDetail, TEXT("TagBased Delegate 数据不匹配"));
		}

		// Pinned Delegate + Unpin 验证
		UGESBPDelegateModeTestBase* LateA = NewObject<UGESBPDelegateModeTestBase>(this, DelegateModeBPClass);
		UGESBPDelegateModeTestBase* LateB = NewObject<UGESBPDelegateModeTestBase>(this, DelegateModeBPClass);
		LateA->PrepareDefaultInputsAndResetOutputs();
		LateB->PrepareDefaultInputsAndResetOutputs();

		BP->BP_SendPinnedDelegateEvent();
		LateA->BP_RegisterLatePinnedDelegateListener();
		if (LateA->PinnedDelegateCount != 1 || LateA->OutPinnedDelStr != BP->InString || LateA->OutPinnedDelArray != BP->InIntArray)
		{
			return FailCase(OutDetail, TEXT("后注册 Delegate 监听者未收到 Pinned 事件或数据不匹配"));
		}

		BP->BP_UnpinDelegateEvent();
		LateB->BP_RegisterLatePinnedDelegateListener();
		if (LateB->PinnedDelegateCount != 0)
		{
			return FailCase(OutDetail, TEXT("Unpin 后新注册 Delegate 不应立即触发"));
		}

		BP->BP_RemoveAllListeners();
		LateA->BP_RemoveAllListeners();
		LateB->BP_RemoveAllListeners();

		OutDetail = TEXT("0/3/8 参数、TagBased 及 Pinned/Unpin Delegate 全部通过");
		return true;
	});
}

// ============================================================================
// Suite 6: 跨层互通 C++ <-> BP（执行已编译保存的 BP_EventTest_CrossLayer）
// ============================================================================
void UGESTestRunner::RunCrossLayerSuite()
{
	const FString Cat = TEXT("跨层互通 C++<->BP");
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	UObject* WorldCtx = GetEffectiveWorldContext();

	if (!CrossLayerBPClass)
	{
		RunCase(Cat, TEXT("6.0 蓝图资产加载检查"), [&](FString& OutDetail) -> bool
		{
			return FailCase(OutDetail, TEXT("BP_EventTest_CrossLayer 未配置或加载失败"));
		});
		return;
	}

	RunCase(Cat, TEXT("6.1 C++ -> BP（FunctionName：基础、复杂容器/对象、Tag 与 Pinned）"), [&](FString& OutDetail) -> bool
	{
		UGESBPCrossLayerTestBase* BP = NewObject<UGESBPCrossLayerTestBase>(this, CrossLayerBPClass);
		BP->PrepareDefaultInputsAndResetOutputs();
		BP->BP_RegisterCppToBPListeners();

		// 1) 基础 7 参数
		const FText SentText = FText::FromString(TEXT("CppToBP_Text"));
		Manager->SendEvent(FEventId(TEXT("Cross.CppToBP.Func.Primitives")), WorldCtx, false,
		                   true, 1024, 9876543210LL, 6.25, FString(TEXT("CppToBP_Str")), FName(TEXT("CppToBP_Name")), SentText);

		// 2) 复杂 7 参数（含结构体、UObject*、Array、Set、Map）
		const FGESComplexStruct SentComplex = MakeSampleComplexStruct(55, TEXT("Cpp2BPComplex"));
		UGESTestObject* SentObj = NewObject<UGESTestObject>(this);
		SentObj->ObjectId = 909;
		const TArray<int32> SentArr = { 1, 3, 5, 7 };
		const TSet<FString> SentSet = { TEXT("X"), TEXT("Y") };
		const TMap<FString, int32> SentMap = { { TEXT("Gold"), 500 } };
		Manager->SendEvent(FEventId(TEXT("Cross.CppToBP.Func.Complex")), WorldCtx, false,
		                   FVector(5.0, 6.0, 7.0), EGESTestEnum::Beta, SentComplex, SentObj, SentArr, SentSet, SentMap);

		// 3) TagBased 事件（C++ 用 FGameplayTag 发送，BP 用 TagBased 接收）
		Manager->SendEvent(FEventId(TAG_GESTest_Cross_CppToBP_Tag), WorldCtx, false, 4096, FString(TEXT("TagFromCpp")));

		// 4) Pinned 事件（C++ 先发 Pinned，BP 后注册）
		const FGESSimpleStruct PinnedStruct(777, TEXT("CppPinnedToBP"), true);
		Manager->SendEvent(FEventId(TEXT("Cross.CppToBP.Func.Pinned")), WorldCtx, true, FString(TEXT("CppPinnedMsg")), PinnedStruct);
		BP->BP_RegisterLatePinnedFromCppListeners();

		if (BP->FuncPrimCount != 1 || !BP->bOutFuncBool || BP->OutFuncInt != 1024 || BP->OutFuncInt64 != 9876543210LL ||
		    !FMath::IsNearlyEqual(BP->OutFuncDouble, 6.25, 1e-4) || BP->OutFuncStr != TEXT("CppToBP_Str") ||
		    BP->OutFuncName != FName(TEXT("CppToBP_Name")) || BP->OutFuncText.ToString() != SentText.ToString())
		{
			return FailCase(OutDetail, TEXT("C++ -> BP FunctionName 基础 7 参数不匹配"));
		}

		if (BP->FuncComplexCount != 1 || !BP->OutFuncVec.Equals(FVector(5.0, 6.0, 7.0), 1e-3) || BP->OutFuncEnum != EGESTestEnum::Beta ||
		    BP->OutFuncComplexStruct != SentComplex || BP->OutFuncObj != SentObj || BP->OutFuncIntArray != SentArr ||
		    !SetsEqual(BP->OutFuncStrSet, SentSet) || !MapsEqual(BP->OutFuncStrIntMap, SentMap))
		{
			return FailCase(OutDetail, TEXT("C++ -> BP FunctionName 复杂 7 参数不匹配"));
		}

		if (BP->FuncTagCount != 1 || BP->OutFuncTagInt != 4096 || BP->OutFuncTagStr != TEXT("TagFromCpp"))
		{
			return FailCase(OutDetail, TEXT("C++ -> BP TagBased 互通失败"));
		}

		if (BP->FuncPinnedCount != 1 || BP->OutFuncPinnedStr != TEXT("CppPinnedMsg") || BP->OutFuncPinnedStruct != PinnedStruct)
		{
			return FailCase(OutDetail, TEXT("C++ Pinned -> BP 后注册监听失败"));
		}

		BP->BP_RemoveAllListeners();
		OutDetail = TEXT("C++ -> BP(FunctionName) 基础/复杂/对象/容器/Tag/Pinned 全部通过");
		return true;
	});

	RunCase(Cat, TEXT("6.2 C++ -> BP（Delegate：float->double、enum->byte、容器与 Pinned）"), [&](FString& OutDetail) -> bool
	{
		UGESBPCrossLayerTestBase* BP = NewObject<UGESBPCrossLayerTestBase>(this, CrossLayerBPClass);
		BP->PrepareDefaultInputsAndResetOutputs();
		BP->BP_RegisterCppToBPListeners();

		// C++ 单精度 float -> 蓝图 Delegate double（ConvertToDouble 自动兼容）
		const float CppFloat = 12.625f;
		Manager->SendEvent(FEventId(TEXT("Cross.CppToBP.Del.FloatToDouble")), WorldCtx, false, CppFloat);

		// C++ 枚举 -> 蓝图 Delegate uint8（ConvertToByte 自动兼容）
		Manager->SendEvent(FEventId(TEXT("Cross.CppToBP.Del.EnumToByte")), WorldCtx, false, EGESTestEnum::Delta);

		// C++ 容器组合 -> 蓝图 Delegate
		const TArray<FGESSimpleStruct> StructArr = { FGESSimpleStruct(11, TEXT("D1"), true), FGESSimpleStruct(22, TEXT("D2"), false) };
		const TSet<int32> IntSet = { 7, 14, 21 };
		const TMap<FString, int32> StrIntMap = { { TEXT("MP"), 80 } };
		Manager->SendEvent(FEventId(TEXT("Cross.CppToBP.Del.Containers")), WorldCtx, false, StructArr, IntSet, StrIntMap);

		// C++ Pinned -> 蓝图后注册 Delegate
		Manager->SendEvent(FEventId(TEXT("Cross.CppToBP.Del.Pinned")), WorldCtx, true, FString(TEXT("CppPinnedDel")), 303);
		BP->BP_RegisterLatePinnedFromCppListeners();

		if (BP->DelFloatToDoubleCount != 1 || !FMath::IsNearlyEqual(BP->OutDelDoubleFromFloat, 12.625, 1e-4))
		{
			return FailCase(OutDetail, TEXT("C++ float -> BP Delegate double 转换失败"));
		}
		if (BP->DelEnumToByteCount != 1 || BP->OutDelByteFromEnum != static_cast<uint8>(EGESTestEnum::Delta))
		{
			return FailCase(OutDetail, TEXT("C++ Enum -> BP Delegate Byte 转换失败"));
		}
		if (BP->DelContainersCount != 1 || BP->OutDelStructArray != StructArr ||
		    !SetsEqual(BP->OutDelIntSet, IntSet) || !MapsEqual(BP->OutDelStrIntMap, StrIntMap))
		{
			return FailCase(OutDetail, TEXT("C++ -> BP Delegate 容器传输失败"));
		}
		if (BP->DelPinnedCount != 1 || BP->OutDelPinnedStr != TEXT("CppPinnedDel") || BP->OutDelPinnedInt != 303)
		{
			return FailCase(OutDetail, TEXT("C++ Pinned -> BP Delegate 后注册失败"));
		}

		BP->BP_RemoveAllListeners();
		OutDetail = TEXT("C++ -> BP(Delegate) 跨精度/跨枚举转换、容器与 Pinned 全部通过");
		return true;
	});

	RunCase(Cat, TEXT("6.3 BP -> C++（UFunction & Lambda：0/8 参数、对象/容器、Tag 互通与 Pinned）"), [&](FString& OutDetail) -> bool
	{
		UGESBPCrossLayerTestBase* BP = NewObject<UGESBPCrossLayerTestBase>(this, CrossLayerBPClass);
		BP->PrepareDefaultInputsAndResetOutputs();
		UGESCppTestReceiver* CppRecv = NewObject<UGESCppTestReceiver>(this);

		Manager->AddListenerFunction(FEventId(TEXT("Cross.BPToCpp.NoParam")), CppRecv, TEXT("OnNoParam"));
		Manager->AddListenerFunction(FEventId(TEXT("Cross.BPToCpp.Primitives")), CppRecv, TEXT("OnEightParam"));

		// 容器与对象/枚举使用 Lambda 接收，覆盖 BP CustomThunk -> C++ Lambda 链路
		TArray<int32> GotArr;
		TSet<FString> GotSet;
		TMap<FString, int32> GotMap;
		Manager->AddLambdaListener(FEventId(TEXT("Cross.BPToCpp.Containers")), CppRecv,
			[&](const TArray<int32>& A, const TSet<FString>& S, const TMap<FString, int32>& M)
			{
				GotArr = A;
				GotSet = S;
				GotMap = M;
			});

		UGESTestObject* GotObj = nullptr;
		EGESTestEnum GotEnum = EGESTestEnum::None;
		FGESComplexStruct GotComplex;
		Manager->AddLambdaListener(FEventId(TEXT("Cross.BPToCpp.ObjectAndEnum")), CppRecv,
			[&](UGESTestObject* O, EGESTestEnum E, const FGESComplexStruct& C)
			{
				GotObj = O;
				GotEnum = E;
				GotComplex = C;
			});

		// BP 用 TagBased 发送，C++ 同时用 Tag EventId 接收
		int32 TagRecvInt = 0;
		FString TagRecvStr;
		Manager->AddLambdaListener(FEventId(TAG_GESTest_Cross_BPToCpp_Tag), CppRecv,
			[&](int32 V, const FString& S)
			{
				TagRecvInt = V;
				TagRecvStr = S;
			});

		BP->BP_SendEventsToCpp();

		if (CppRecv->ReceivedCount != 2 || CppRecv->LastBool != BP->bSendBool || CppRecv->LastInt32 != BP->SendInt ||
		    CppRecv->LastInt64 != BP->SendInt64 || !FMath::IsNearlyEqual(CppRecv->LastDouble, BP->SendDouble, 1e-6) ||
		    CppRecv->LastString != BP->SendString || CppRecv->LastName != BP->SendName ||
		    !CppRecv->LastVector.Equals(BP->SendVector, 1e-3) || CppRecv->LastSimpleStruct != BP->SendSimpleStruct)
		{
			return FailCase(OutDetail, TEXT("BP -> C++ 0参数或 8参数 UFunction 接收值不匹配"));
		}

		if (GotArr != BP->SendIntArray || !SetsEqual(GotSet, BP->SendStringSet) || !MapsEqual(GotMap, BP->SendStringIntMap))
		{
			return FailCase(OutDetail, TEXT("BP -> C++ 容器 Lambda 接收不匹配"));
		}
		if (GotObj != BP->SendObject || GotEnum != BP->SendEnum || GotComplex != BP->SendComplexStruct)
		{
			return FailCase(OutDetail, TEXT("BP -> C++ 对象/枚举/复杂结构体 Lambda 接收不匹配"));
		}
		if (TagRecvInt != BP->SendInt || TagRecvStr != BP->SendString)
		{
			return FailCase(OutDetail, TEXT("BP TagBased -> C++ Tag 监听互通失败"));
		}

		// BP 发送 Pinned -> C++ 后注册 Lambda 立即接收
		BP->BP_SendPinnedEventToCpp();
		FString PinnedStr;
		TArray<int32> PinnedArr;
		Manager->AddLambdaListener(FEventId(TEXT("Cross.BPToCpp.Pinned")), CppRecv,
			[&](const FString& S, const TArray<int32>& A)
			{
				PinnedStr = S;
				PinnedArr = A;
			});

		if (PinnedStr != BP->SendString || PinnedArr != BP->SendIntArray)
		{
			return FailCase(OutDetail, TEXT("BP Pinned -> C++ 后注册接收不匹配"));
		}

		OutDetail = TEXT("BP -> C++(UFunction + Lambda) 0/8参数、容器、对象/枚举/结构体、Tag 与 Pinned 全部通过");
		return true;
	});
}

void UGESTestRunner::RunMultiBlueprintSuite()
{
	const FString Cat = TEXT("跨多蓝图 K2Node");

	RunCase(Cat, TEXT("7.1 四蓝图独立资产：A/B/C 三蓝图同听 + D 蓝图发送、局部解绑、链式转发与跨蓝图 Pinned"), [&](FString& OutDetail) -> bool
	{
		if (!MultiBPSenderBPClass || !MultiBPListenerABPClass || !MultiBPListenerBBPClass || !MultiBPListenerCBPClass)
		{
			return FailCase(OutDetail, TEXT("未配置跨多蓝图测试类（Sender D / Listener A / Listener B / Listener C）"));
		}

		UGESBPMultiSenderTestBase* SenderD = NewObject<UGESBPMultiSenderTestBase>(this, MultiBPSenderBPClass);
		UGESBPMultiListenerTestBase* ListenerA = NewObject<UGESBPMultiListenerTestBase>(this, MultiBPListenerABPClass);
		UGESBPMultiListenerTestBase* ListenerB = NewObject<UGESBPMultiListenerTestBase>(this, MultiBPListenerBBPClass);
		UGESBPMultiListenerTestBase* ListenerC = NewObject<UGESBPMultiListenerTestBase>(this, MultiBPListenerCBPClass);

		SenderD->PrepareDefaultInputs();
		ListenerA->ResetOutputs();
		ListenerB->ResetOutputs();
		ListenerC->ResetOutputs();
		ListenerA->bEnableRelayOnReceive = true;
		ListenerA->RelayPayloadPrefix = TEXT("RelayFrom_A_To_B_And_C");

		ListenerA->BP_RegisterMultiBPListeners();
		ListenerB->BP_RegisterMultiBPListeners();
		ListenerC->BP_RegisterMultiBPListeners();

		// 1) D 蓝图（仅含 SendEvent）广播 -> A(Func)、B(Delegate)、C(Func) 三个独立蓝图同时接收，且 A 链式转发给 B & C
		SenderD->BP_SendMultiBPBroadcast();

		auto VerifyBroadcast = [&](const UGESBPMultiListenerTestBase* L, int32 ExpectedCount) -> bool
		{
			return L->BroadcastCount == ExpectedCount && L->OutInt == SenderD->InBroadcastInt &&
			       L->OutMsg == SenderD->InBroadcastMsg && L->OutVec.Equals(SenderD->InBroadcastVec, 1e-3) &&
			       L->OutArr == SenderD->InBroadcastArr;
		};

		if (!VerifyBroadcast(ListenerA, 1) || !VerifyBroadcast(ListenerB, 1) || !VerifyBroadcast(ListenerC, 1))
		{
			return FailCase(OutDetail, TEXT("D 蓝图广播 -> A/B/C 三蓝图独立接收数据不匹配"));
		}

		if (ListenerB->RelayCount != 1 || ListenerB->OutRelayMsg != ListenerA->RelayPayloadPrefix || ListenerB->OutRelaySeq != SenderD->InBroadcastInt ||
		    ListenerC->RelayCount != 1 || ListenerC->OutRelayMsg != ListenerA->RelayPayloadPrefix || ListenerC->OutRelaySeq != SenderD->InBroadcastInt)
		{
			return FailCase(OutDetail, TEXT("链式转发 D -> A -> B & C 数据不匹配"));
		}

		// 2) 仅解绑 B 蓝图后 D 再发一次 -> A/C 递增至 2，B 保持 1 不再触发
		ListenerB->BP_RemoveAllListeners();
		ListenerA->bEnableRelayOnReceive = false;
		SenderD->InBroadcastInt = 4096;
		SenderD->BP_SendMultiBPBroadcast();

		if (ListenerA->BroadcastCount != 2 || ListenerA->OutInt != 4096 ||
		    ListenerC->BroadcastCount != 2 || ListenerC->OutInt != 4096 ||
		    ListenerB->BroadcastCount != 1)
		{
			return FailCase(OutDetail, TEXT("解绑 B 后 D 二次发送：A/C 应继续接收且 B 不再触发"));
		}

		// 3) 跨蓝图 Pinned：D 发送 Pinned -> 晚到 B & C 双双立即收到 -> D Unpin 后新实例不触发
		SenderD->BP_SendMultiBPPinned();
		ListenerB->BP_RegisterLatePinnedListener();
		ListenerC->BP_RegisterLatePinnedListener();
		if (ListenerB->PinnedCount != 1 || ListenerB->OutPinnedMsg != SenderD->InPinnedMsg ||
		    ListenerC->PinnedCount != 1 || ListenerC->OutPinnedMsg != SenderD->InPinnedMsg)
		{
			return FailCase(OutDetail, TEXT("跨蓝图 Pinned（D -> 晚到 B & C）未全部立即送达"));
		}

		SenderD->BP_UnpinMultiBPPinned();
		UGESBPMultiListenerTestBase* LateAfterUnpin = NewObject<UGESBPMultiListenerTestBase>(this, MultiBPListenerCBPClass);
		LateAfterUnpin->ResetOutputs();
		LateAfterUnpin->BP_RegisterLatePinnedListener();
		if (LateAfterUnpin->PinnedCount != 0)
		{
			return FailCase(OutDetail, TEXT("跨蓝图 UnpinEvent 后新监听蓝图仍被误触发"));
		}

		ListenerA->BP_RemoveAllListeners();
		ListenerB->BP_RemoveAllListeners();
		ListenerC->BP_RemoveAllListeners();
		LateAfterUnpin->BP_RemoveAllListeners();

		OutDetail = TEXT("四蓝图独立资产（A[Func]+B[Del]+C[Func] 监听，D 发送）全广播、局部解绑、链式转发与 Pinned/Unpin 全部通过");
		return true;
	});
}
