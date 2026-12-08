#pragma once

#include "CoreMinimal.h"
#include "UObject/UnrealType.h"
#include "UObject/GCObject.h"
#include "UObject/ObjectKey.h"
#include "GameEventTypes.h"
#include "GameEventPropertyHelper.h"
#include "Logger.h"
#include <atomic>

class UGameEventBlueprintLibrary;
class UAsyncGameEventListener;
class UGameEventListenerComponent;
class FGameEventTypeManager;

class GAMEEVENTSYSTEM_API FGameEventManager : public FGCObject
{
public:
	FGameEventManager();
	virtual ~FGameEventManager() override;
	FGameEventManager(const FGameEventManager&) = delete;
	FGameEventManager& operator=(const FGameEventManager&) = delete;
	FGameEventManager(FGameEventManager&&) = delete;
	FGameEventManager& operator=(FGameEventManager&&) = delete;

	/** 获取事件管理器：传入 WorldContextObject 时自动路由到所属 GameInstance 的独立实例，无 World 时回退默认实例 */
	static TSharedPtr<FGameEventManager> Get(const UObject* WorldContextObject = nullptr);
	static void Shutdown();

	void Clear();

	/** 清理归属指定旧 UWorld 的失效监听者与关卡级粘性事件，防止切关泄漏 */
	void CleanupForWorld(const UWorld* World);

	/** 清扫已被 GC 销毁的监听者在 ReceiverMap、EventMap 与 LambdaListenerMap 中的僵尸条目 */
	void PurgeStaleReceivers();

	/** 返回当前 ReceiverMap 的键数量（供诊断与内存泄漏回归测试校验） */
	int32 GetReceiverMapCount() const;

#if WITH_EDITOR
	/** 编辑器期 C++ 侧签名自动上报委托（零建表：C++ 注册或发送事件时自动通知 FGameEventTypeManager） */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnNativeEventSignatureObserved, const FString& /*EventName*/, TArrayView<const FProperty* const> /*ParamProperties*/);
	static FOnNativeEventSignatureObserved OnNativeEventSignatureObserved;

	/** 向编辑器签名管理器广播 C++ 侧观测到的事件参数签名 */
	static void NotifyNativeEventSignature(const FString& EventName, TArrayView<const FProperty* const> ParamProperties);
#endif

	//~ Begin FGCObject Interface
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override;
	//~ End FGCObject Interface

#pragma region "static"
	static void GetFunctionParameters(const UFunction* Function, TArray<FProperty*>& OutParamProperties);

	static bool ValidateFunctionParameters(const UFunction* Function, const TArray<FPropertyContext>& PropertyContexts);
	static bool IsParameterCompatible(const FProperty* ExpectedParam, const FProperty* ProvidedParam);
#pragma endregion "static"

#pragma region "Listener"
	void AddListener(const FEventId& EventId, const FListenerContext& Listener);

	void AddListenerFunction(const FEventId& EventId, UObject* Receiver, const FString& FunctionName);

	void RemoveListener(const FEventId& EventId, const FListenerContext& Listener);

	/**
	 * Remove a specific function listener for a given receiver.
	 * @param EventId Event identifier
	 * @param Receiver Receiver object
	 * @param FunctionName Function name
	 */
	void RemoveListener(const FEventId& EventId, UObject* Receiver, const FString& FunctionName);

	/**
	 * Remove all listeners for a given receiver in a specific event.
	 * @param EventId Event identifier
	 * @param Receiver Receiver object
	 */
	void RemoveAllListenersForReceiver(const FEventId& EventId, const UObject* Receiver);

	/**
	 * Remove a Lambda listener by ID.
	 * @param EventId Event identifier
	 * @param LambdaListenerId Listener ID returned by AddLambdaListener
	 */
	void RemoveLambdaListener(const FEventId& EventId, const FString& LambdaListenerId);

	/**
	 * Register a C++ Lambda listener with automatic parameter type deduction (0-N parameters).
	 *
	 * @tparam Lambda Lambda expression type (auto-deduced)
	 * @param EventId Event identifier
	 * @param Receiver Receiver object for lifecycle tracking
	 * @param InLambda Lambda callback
	 * @return Listener ID for subsequent removal
	 */
	template<typename Lambda>
	FString AddLambdaListener(const FEventId& EventId, UObject* Receiver, Lambda&& InLambda);
#pragma endregion "Listener"

#pragma region "Send"
	bool SendEvent(const FEventContext& EventContext);

	/**
	 * Generic variadic SendEvent supporting 0-N parameters with automatic FProperty caching.
	 *
	 * @tparam Args Variadic parameter types (auto-deduced)
	 * @param EventId Event identifier
	 * @param WorldContext World context object
	 * @param bPinned Whether to persist the event payload for late-joining listeners
	 * @param Params Variadic parameter list
	 * @return Whether the event dispatch succeeded
	 */
	template<typename... Args>
	bool SendEvent(const FEventId& EventId, UObject* WorldContext, const bool bPinned, Args&&... Params);

private:
	/** 热路径轻量派发快照，避免锁外拷贝 FunctionName FString 与堆克隆 TFunction */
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
	bool SendEventInternal(const FEventId& EventId, UObject* WorldContext, const bool bPinned, const TArray<FPropertyContext>& PropertyContexts);
	void SendEventInternal(const FDispatchListenerSnapshot& Listener);
	void SendPropertyEvent(const FDispatchListenerSnapshot& Listener, const FEventId& EventId, const TArray<FPropertyContext>& PropertyContexts);
	void SendFunctionEvent(UObject* ReceiverObj, UFunction* Func, const TArray<FPropertyContext>& PropertyContexts);

	void ProcessFunctionParameters(const TArray<FProperty*>& Params, const TArray<FPropertyContext>& PropertyContexts, uint8* ParamsBuffer, const FString& FunctionName);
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
	void RemoveListenerFromEvent(const FEventId& EventId, const FListenerContext& Listener);
	/** 锁内按缓存的 FObjectKey 同步清理 ReceiverMap 中的僵尸条目 */
	void RemoveReceiverEntryLocked(const FObjectKey& ReceiverKey, const FEventId& EventId, const FListenerContext& Listener);

#pragma endregion "Send"

#pragma region "Other Event"

public:
	bool HasEvent(const FEventId& EventId);
	int32 GetEventListenerCount(const FEventId& EventId);
	void UnpinEvent(const FEventId& EventId);
	void RemoveAllListenersForReceiver(const UObject* Receiver);

private:
	void CreateEventLocked(const FEventId& EventId, const bool bPinned = false);
	void DeleteEventLocked(const FEventId& EventId);
#pragma endregion

	static FCriticalSection SingletonCriticalSection;
	static TSharedPtr<FGameEventManager> PrivateDefaultManager;

	mutable FCriticalSection CriticalSection;

	TMap<FEventId, FEventContext> EventMap;

	TMap<FObjectKey, TArray<FListener>> ReceiverMap;

	// Lambda listener mapping table for fast removal by ID
	TMap<FString, FListenerContext> LambdaListenerMap;

	// Atomic counter to generate unique Lambda listener IDs
	std::atomic<uint64> LambdaListenerIdCounter;

	/** PostGC 自动清扫僵尸接收者的委托句柄 */
	FDelegateHandle PostGarbageCollectHandle;
};

template<typename Lambda>
FString FGameEventManager::AddLambdaListener(const FEventId& EventId, UObject* Receiver, Lambda&& InLambda)
{
	if (!Receiver)
	{
		GES_LOG_DISPLAY(TEXT("GameEventManager:AddLambdaListener, Receiver cannot be null for Lambda listener"));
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
