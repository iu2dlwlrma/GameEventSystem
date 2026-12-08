#pragma once

#include "CoreMinimal.h"
#include "UObject/UnrealType.h"
#include "UObject/GCObject.h"
#include "UObject/ObjectKey.h"
#include "GameEventTypes.h"
#include "GameEventPropertyHelper.h"
#include "Logger.h"
#include <atomic>

/**
 * 线程安全的事件总线管理器，支持 UFunction、C++ Lambda、蓝图动态委托三路派发与粘性事件 GC 持有。
 * 正常运行时由 UGameEventSubsystem 按 GameInstance 独立持有；无 World 上下文时回退默认实例。
 */
class GAMEEVENTSYSTEM_API FGameEventManager : public FGCObject
{
public:
	FGameEventManager();
	virtual ~FGameEventManager() override;
	FGameEventManager(const FGameEventManager&) = delete;
	FGameEventManager& operator=(const FGameEventManager&) = delete;
	FGameEventManager(FGameEventManager&&) = delete;
	FGameEventManager& operator=(FGameEventManager&&) = delete;

	/** 获取事件管理器：传入 WorldContextObject 时路由到所属 GameInstance 的独立实例，否则回退默认实例 */
	static TSharedPtr<FGameEventManager> Get(const UObject* WorldContextObject = nullptr);
	/** 释放全局默认管理器实例 */
	static void Shutdown();

	/** 清空所有事件、监听器与粘性载荷 */
	void Clear();

	/** 清理归属指定旧 UWorld 的失效监听者与关卡级粘性事件，防止切关泄漏 */
	void CleanupForWorld(const UWorld* World);

	/** 清扫已被 GC 销毁的监听者在 ReceiverMap、EventMap 与 LambdaListenerMap 中的僵尸条目 */
	void PurgeStaleReceivers();

	/** 返回当前 ReceiverMap 的键数量（供诊断与内存泄漏测试使用） */
	int32 GetReceiverMapCount() const;

#if WITH_EDITOR
	/** 编辑器期 C++ 侧签名自动上报委托（零建表：自动通知 FGameEventTypeManager） */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnNativeEventSignatureObserved, const FString& /*EventName*/, TArrayView<const FProperty* const> /*ParamProperties*/);
	static FOnNativeEventSignatureObserved OnNativeEventSignatureObserved;

	/** 在 GameThread 向编辑器签名管理器广播 C++ 侧观测到的事件参数签名 */
	static void NotifyNativeEventSignature(const FString& EventName, TArrayView<const FProperty* const> ParamProperties);
#endif

	//~ Begin FGCObject Interface
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override;
	//~ End FGCObject Interface

	/** 提取 UFunction 的所有输入参数属性（含引用参数，排除纯输出与返回值） */
	static void GetFunctionParameters(const UFunction* Function, TArray<FProperty*>& OutParamProperties);
	/** 校验提供的参数上下文与目标 UFunction 的参数数量及类型是否兼容 */
	static bool ValidateFunctionParameters(const UFunction* Function, const TArray<FPropertyContext>& PropertyContexts);
	/** 判断两个反射属性类型是否兼容（支持容器递归、枚举/字节、继承链与 float/double 互通） */
	static bool IsParameterCompatible(const FProperty* ExpectedParam, const FProperty* ProvidedParam);

	/** 注册监听器；若目标事件已钉选（Pinned），会在锁外立即补发粘性载荷 */
	void AddListener(const FEventId& EventId, const FListenerContext& Listener);
	/** 按函数名注册 UFunction 监听器 */
	void AddListenerFunction(const FEventId& EventId, UObject* Receiver, const FString& FunctionName);

	/** 移除指定事件下的匹配监听器 */
	void RemoveListener(const FEventId& EventId, const FListenerContext& Listener);
	/** 按接收者与函数名移除指定事件下的监听器 */
	void RemoveListener(const FEventId& EventId, UObject* Receiver, const FString& FunctionName);
	/** 移除指定接收者在单个事件下的全部监听器 */
	void RemoveAllListenersForReceiver(const FEventId& EventId, const UObject* Receiver);
	/** 按唯一 ID 移除 C++ Lambda 监听器 */
	void RemoveLambdaListener(const FEventId& EventId, const FString& LambdaListenerId);

	/** 注册自动推导 0~N 参数类型的 C++ Lambda 监听器，返回用于后续移除的唯一 ID */
	template<typename Lambda>
	FString AddLambdaListener(const FEventId& EventId, UObject* Receiver, Lambda&& InLambda);

	/** 按 FEventContext 发送事件 */
	bool SendEvent(const FEventContext& EventContext);

	/** 泛型变参发送事件（0~N 参数，自动缓存合成 FProperty） */
	template<typename... Args>
	bool SendEvent(const FEventId& EventId, UObject* WorldContext, const bool bPinned, Args&&... Params);

	/** 查询事件是否当前存在（有活跃监听器或已钉选） */
	bool HasEvent(const FEventId& EventId);
	/** 返回指定事件当前的监听器数量 */
	int32 GetEventListenerCount(const FEventId& EventId);
	/** 解除指定事件的粘性状态并释放其深拷贝载荷；若无监听器则一并移除事件 */
	void UnpinEvent(const FEventId& EventId);
	/** 移除指定接收者在所有事件下的全部监听器 */
	void RemoveAllListenersForReceiver(const UObject* Receiver);

private:
	/** 热路径轻量派发快照，避免锁外拷贝 FunctionName 与堆克隆 TFunction */
	struct FDispatchListenerSnapshot
	{
		TWeakObjectPtr<> Receiver;
		TWeakObjectPtr<UFunction> Function;
		FEventPropertyDelegate PropertyDelegate;
		TSharedPtr<TFunction<void(const TArray<FPropertyContext>&)>> LambdaFunction;

		bool IsValid() const
		{
			return Receiver.IsValid() && (PropertyDelegate.IsBound() || LambdaFunction.IsValid() || Function.IsValid());
		}

		FString ToDebugString() const
		{
			if (!Receiver.IsValid())
			{
				return TEXT("Invalid Receiver");
			}
			if (const UFunction* Func = Function.Get())
			{
				return FString::Printf(TEXT("%s::%s"), *Receiver->GetName(), *Func->GetName());
			}
			if (PropertyDelegate.IsBound())
			{
				return FString::Printf(TEXT("%s::%s"), *Receiver->GetName(), *PropertyDelegate.GetFunctionName().ToString());
			}
			return FString::Printf(TEXT("%s::Lambda"), *Receiver->GetName());
		}
	};

	bool DispatchEventInternal(const FEventId& EventId, UObject* WorldContext, bool bPinned, const TArray<FPropertyContext>& PropertyContexts, const FListenerContext* SpecificTarget);
	void SendEventInternal(const FDispatchListenerSnapshot& Listener);
	void SendPropertyEvent(const FDispatchListenerSnapshot& Listener, const FEventId& EventId, const TArray<FPropertyContext>& PropertyContexts);
	void SendFunctionEvent(UObject* ReceiverObj, UFunction* Func, const TArray<FPropertyContext>& PropertyContexts);

	void ProcessFunctionParameters(const TArray<FProperty*>& Params, const TArray<FPropertyContext>& PropertyContexts, uint8* ParamsBuffer);
	void CopyPropertyByType(const FProperty* DestProperty, const FPropertyContext& PropertyContext, uint8* ParamsBuffer);
	void HandleCompatiblePropertyTypes(FProperty* DestProperty, const FPropertyContext& PropertyContext, uint8* ParamsBuffer);

	void CopyMapProperty(const FMapProperty* SrcMapProp, const FMapProperty* DestMapProp, const void* SrcPtr, void* DestPtr);
	void CopySetProperty(const FSetProperty* SrcSetProp, const FSetProperty* DestSetProp, const void* SrcPtr, void* DestPtr);
	void CopyArrayProperty(const FArrayProperty* SrcArrayProp, const FArrayProperty* DestArrayProp, const void* SrcPtr, void* DestPtr);
	void CopyStructProperty(FProperty* DestProperty, const FStructProperty* StructProp, const void* SrcPtr, uint8* ParamsBuffer);
	void CopyObjectProperty(FProperty* DestProperty, const FObjectProperty* ObjProp, const void* SrcPtr, uint8* ParamsBuffer);
	void CopyByteToEnumProperty(FProperty* DestProperty, const FByteProperty* ByteProp, const void* SrcPtr, uint8* ParamsBuffer);
	void CopyEnumToByteProperty(FProperty* DestProperty, const FEnumProperty* EnumProp, const void* SrcPtr, uint8* ParamsBuffer);
	void CopyFloatDoubleProperty(FProperty* DestProperty, const FProperty* SrcProp, const void* SrcPtr, uint8* ParamsBuffer);

	int32 RemoveListenersForReceiverInternal(const UObject* Receiver, const TSet<FEventId>* EventsToProcess = nullptr);
	void RemoveListenerFromEventLocked(const FEventId& EventId, const FListenerContext& Listener);
	/** 锁内同步清理单个监听器在 LambdaListenerMap 与 ReceiverMap 中的索引记录 */
	void UnregisterListenerIndicesLocked(const FEventId& EventId, const FListenerContext& Listener);
	/** 锁内按缓存的 FObjectKey 清理 ReceiverMap 对应条目 */
	void RemoveReceiverEntryLocked(const FObjectKey& ReceiverKey, const FEventId& EventId, const FListenerContext& Listener);
	/** 锁内清扫事件下已失效的弱引用监听器，返回清理数量 */
	int32 PruneStaleListenersLocked(const FEventId& EventId, FEventContext& EventCtx);
	void CreateEventLocked(const FEventId& EventId, const bool bPinned = false);

	static FCriticalSection SingletonCriticalSection;
	static TSharedPtr<FGameEventManager> PrivateDefaultManager;

	mutable FCriticalSection CriticalSection;

	TMap<FEventId, FEventContext> EventMap;
	TMap<FObjectKey, TArray<FListener>> ReceiverMap;
	TMap<FString, FListenerContext> LambdaListenerMap;

	std::atomic<uint64> LambdaListenerIdCounter;
	FDelegateHandle PostGarbageCollectHandle;
};

template<typename Lambda>
FString FGameEventManager::AddLambdaListener(const FEventId& EventId, UObject* Receiver, Lambda&& InLambda)
{
	if (!Receiver)
	{
		GES_LOG_ERROR(TEXT("Event[%s] - Receiver cannot be null for Lambda listener"), *EventId.GetName());
		return FString();
	}

	auto WrapperLambda = FGameEventPropertyHelper::CreatePropertyWrapperFromLambda(std::forward<Lambda>(InLambda));
	const uint64 UniqueId = LambdaListenerIdCounter.fetch_add(1);
	const FString FunctionName = FString::Printf(TEXT("%s.lambda.%llu"), *EventId.ToString(), UniqueId);

	FListenerContext Listener;
	Listener.Receiver = Receiver;
	Listener.ReceiverKey = FObjectKey(Receiver);
	Listener.LambdaFunction = MakeShared<TFunction<void(const TArray<FPropertyContext>&)>>(MoveTemp(WrapperLambda));
	Listener.FunctionName = FunctionName;

	AddListener(EventId, Listener);

#if WITH_EDITOR
	if (EventId.IsValid())
	{
		TArray<const FProperty*> ParamProps;
		FGameEventPropertyHelper::CollectLambdaParameterProperties<Lambda>(ParamProps);
		NotifyNativeEventSignature(EventId.GetName(), ParamProps);
	}
#endif

	return FunctionName;
}

template<typename... Args>
bool FGameEventManager::SendEvent(const FEventId& EventId, UObject* WorldContext, const bool bPinned, Args&&... Params)
{
	if (!WorldContext || !EventId.IsValid())
	{
		return false;
	}

	constexpr size_t ParamCount = sizeof...(Args);

	if constexpr (ParamCount == 0)
	{
#if WITH_EDITOR
		NotifyNativeEventSignature(EventId.GetName(), TArrayView<const FProperty* const>());
#endif
		static const TArray<FPropertyContext> EmptyContexts;
		return DispatchEventInternal(EventId, WorldContext, bPinned, EmptyContexts, nullptr);
	}
	else
	{
		TArray<FPropertyContext> PropertyContexts;
		PropertyContexts.Reserve(ParamCount);

#if WITH_EDITOR
		const FProperty* ObservedProps[ParamCount];
		int32 ObservedCount = 0;
#endif

		([&](auto&& Arg)
		{
			using ArgType = std::decay_t<decltype(Arg)>;

			static_assert(!std::is_array_v<ArgType> ||
			              !(std::is_same_v<std::remove_cv_t<std::remove_extent_t<ArgType>>, char> ||
			                std::is_same_v<std::remove_cv_t<std::remove_extent_t<ArgType>>, wchar_t>),
			              "Cannot pass string literals like TEXT(\"string\") directly; wrap with FString(TEXT(\"string\")).");

			if (FProperty* Property = FGameEventPropertyHelper::GetPropertyForType<ArgType>(WorldContext, Arg))
			{
				PropertyContexts.Add(FPropertyContext(Property, const_cast<void*>(static_cast<const void*>(&Arg))));
#if WITH_EDITOR
				ObservedProps[ObservedCount++] = Property;
#endif
			}
		}(std::forward<Args>(Params)), ...);

#if WITH_EDITOR
		NotifyNativeEventSignature(EventId.GetName(), TArrayView<const FProperty* const>(ObservedProps, ObservedCount));
#endif

		return DispatchEventInternal(EventId, WorldContext, bPinned, PropertyContexts, nullptr);
	}
}
