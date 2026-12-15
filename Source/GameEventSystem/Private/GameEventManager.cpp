#include "GameEventManager.h"
#include "GameEventSubsystem.h"
#include "GameEventTypes.h"
#include "Logger.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UnrealType.h"

FCriticalSection FGameEventManager::SingletonCriticalSection;
TSharedPtr<FGameEventManager> FGameEventManager::PrivateDefaultManager = nullptr;

#if WITH_EDITOR
FGameEventManager::FOnNativeEventSignatureObserved FGameEventManager::OnNativeEventSignatureObserved;

void FGameEventManager::NotifyNativeEventSignature(const FString& EventName, TArrayView<const FProperty* const> ParamProperties)
{
	// 编辑器签名上报与蓝图引脚刷新必须在 GameThread 执行，同时避免多线程触发 MulticastDelegate 的 MTAccessDetector
	if (!IsInGameThread() || EventName.IsEmpty() || !OnNativeEventSignatureObserved.IsBound())
	{
		return;
	}
	OnNativeEventSignatureObserved.Broadcast(EventName, ParamProperties);
}
#endif

FGameEventManager::FGameEventManager() : LambdaListenerIdCounter(1)
{
	PostGarbageCollectHandle = FCoreUObjectDelegates::GetPostGarbageCollect().AddRaw(
		this, &FGameEventManager::PurgeStaleReceivers);
}

FGameEventManager::~FGameEventManager()
{
	if (PostGarbageCollectHandle.IsValid())
	{
		FCoreUObjectDelegates::GetPostGarbageCollect().Remove(PostGarbageCollectHandle);
		PostGarbageCollectHandle.Reset();
	}
	Clear();
}

TSharedPtr<FGameEventManager> FGameEventManager::Get(const UObject* WorldContextObject)
{
	if (WorldContextObject)
	{
		if (TSharedPtr<FGameEventManager> SubsystemManager = UGameEventSubsystem::ResolveEventManager(WorldContextObject))
		{
			return SubsystemManager;
		}
	}

	FScopeLock Lock(&SingletonCriticalSection);
	if (!PrivateDefaultManager.IsValid())
	{
		PrivateDefaultManager = MakeShared<FGameEventManager>();
	}
	return PrivateDefaultManager;
}

void FGameEventManager::Shutdown()
{
	TSharedPtr<FGameEventManager> ManagerToReset;
	{
		FScopeLock Lock(&SingletonCriticalSection);
		ManagerToReset = MoveTemp(PrivateDefaultManager);
	}

	if (ManagerToReset.IsValid())
	{
		ManagerToReset->Clear();
		ManagerToReset.Reset();
	}
}

void FGameEventManager::Clear()
{
	FScopeLock Lock(&CriticalSection);
	EventMap.Empty();
	ReceiverMap.Empty();
	LambdaListenerMap.Empty();
	LambdaListenerIdCounter.store(1);
}

void FGameEventManager::CleanupForWorld(const UWorld* World)
{
	if (!World)
	{
		return;
	}

	FScopeLock Lock(&CriticalSection);

	int32 RemovedListeners = 0;
	int32 UnpinnedEvents = 0;

	for (auto It = EventMap.CreateIterator(); It; ++It)
	{
		FEventContext& EventCtx = It.Value();

		for (int32 i = EventCtx.Listeners.Num() - 1; i >= 0; --i)
		{
			const FListenerContext& Listener = EventCtx.Listeners[i];
			UObject* ReceiverObj = Listener.Receiver.Get();
			if (!ReceiverObj || ReceiverObj->GetWorld() == World)
			{
				UnregisterListenerIndicesLocked(It.Key(), Listener);
				EventCtx.Listeners.RemoveAt(i);
				++RemovedListeners;
			}
		}

		// 切关时释放归属该旧关卡的粘性事件，防止旧关卡 Actor 被 FGCObject 钉死造成 GC 泄漏
		if (EventCtx.bPinned && EventCtx.PinnedWorld.Get() == World)
		{
			EventCtx.bPinned = false;
			EventCtx.PinnedPayload.Reset();
			EventCtx.PinnedWorld.Reset();
			EventCtx.PropertyContexts.Empty();
			++UnpinnedEvents;
		}

		if (EventCtx.Listeners.Num() == 0 && !EventCtx.bPinned)
		{
			It.RemoveCurrent();
		}
	}

	for (auto RcvIt = ReceiverMap.CreateIterator(); RcvIt; ++RcvIt)
	{
		UObject* Obj = RcvIt.Key().ResolveObjectPtr();
		if (!Obj || Obj->GetWorld() == World || RcvIt.Value().Num() == 0)
		{
			RcvIt.RemoveCurrent();
		}
	}

	if (RemovedListeners > 0 || UnpinnedEvents > 0)
	{
		GES_LOG(TEXT("world cleaned, world=%s removed_listeners=%d unpinned_events=%d"),
		        *World->GetName(), RemovedListeners, UnpinnedEvents);
	}
}

void FGameEventManager::PurgeStaleReceivers()
{
	FScopeLock Lock(&CriticalSection);

	for (auto RcvIt = ReceiverMap.CreateIterator(); RcvIt; ++RcvIt)
	{
		if (!RcvIt.Key().ResolveObjectPtr() || RcvIt.Value().Num() == 0)
		{
			RcvIt.RemoveCurrent();
		}
	}

	for (auto It = EventMap.CreateIterator(); It; ++It)
	{
		FEventContext& EventCtx = It.Value();
		for (int32 i = EventCtx.Listeners.Num() - 1; i >= 0; --i)
		{
			if (!EventCtx.Listeners[i].Receiver.IsValid())
			{
				const FListenerContext& Stale = EventCtx.Listeners[i];
				if (Stale.LambdaFunction.IsValid() && !Stale.FunctionName.IsEmpty())
				{
					LambdaListenerMap.Remove(Stale.FunctionName);
				}
				EventCtx.Listeners.RemoveAt(i);
			}
		}

		if (EventCtx.Listeners.Num() == 0 && !EventCtx.bPinned)
		{
			It.RemoveCurrent();
		}
	}
}

int32 FGameEventManager::GetReceiverMapCount() const
{
	FScopeLock Lock(&CriticalSection);
	return ReceiverMap.Num();
}

void FGameEventManager::UnregisterListenerIndicesLocked(const FEventId& EventId, const FListenerContext& Listener)
{
	if (Listener.LambdaFunction.IsValid() && !Listener.FunctionName.IsEmpty())
	{
		LambdaListenerMap.Remove(Listener.FunctionName);
	}
	RemoveReceiverEntryLocked(Listener.ReceiverKey, EventId, Listener);
}

void FGameEventManager::RemoveReceiverEntryLocked(const FObjectKey& ReceiverKey, const FEventId& EventId, const FListenerContext& Listener)
{
	if (ReceiverKey == FObjectKey())
	{
		return;
	}

	TArray<FListener>* Contexts = ReceiverMap.Find(ReceiverKey);
	if (!Contexts)
	{
		return;
	}

	// 接收者已失效时直接整条移除，避免保留空壳键
	if (!ReceiverKey.ResolveObjectPtr())
	{
		ReceiverMap.Remove(ReceiverKey);
		return;
	}

	for (int32 j = Contexts->Num() - 1; j >= 0; --j)
	{
		const FListener& Context = (*Contexts)[j];
		if (Context.EventId == EventId && Context.Listener == Listener)
		{
			Contexts->RemoveAt(j);
			break;
		}
	}

	if (Contexts->Num() == 0)
	{
		ReceiverMap.Remove(ReceiverKey);
	}
}

int32 FGameEventManager::PruneStaleListenersLocked(const FEventId& EventId, FEventContext& EventCtx)
{
	int32 PrunedCount = 0;
	for (int32 i = EventCtx.Listeners.Num() - 1; i >= 0; --i)
	{
		if (!EventCtx.Listeners[i].Receiver.IsValid())
		{
			const FListenerContext Stale = EventCtx.Listeners[i];
			UnregisterListenerIndicesLocked(EventId, Stale);
			EventCtx.Listeners.RemoveAt(i);
			++PrunedCount;
		}
	}
	return PrunedCount;
}

void FGameEventManager::AddReferencedObjects(FReferenceCollector& Collector)
{
	FScopeLock Lock(&CriticalSection);

	for (TPair<FEventId, FEventContext>& Pair : EventMap)
	{
		if (Pair.Value.bPinned && Pair.Value.PinnedPayload.IsValid())
		{
			Pair.Value.PinnedPayload->AddReferencedObjects(Collector);
		}
	}
}

FString FGameEventManager::GetReferencerName() const
{
	return TEXT("FGameEventManager");
}

void FGameEventManager::GetFunctionParameters(const UFunction* Function, TArray<FProperty*>& OutParamProperties)
{
	if (!Function)
	{
		return;
	}

	for (TFieldIterator<FProperty> PropIt(Function); PropIt && (PropIt->PropertyFlags & CPF_Parm); ++PropIt)
	{
		if (!PropIt->HasAnyPropertyFlags(CPF_OutParm) || PropIt->HasAnyPropertyFlags(CPF_ReferenceParm))
		{
			OutParamProperties.Add(*PropIt);
		}
	}
}

bool FGameEventManager::ValidateFunctionParameters(const UFunction* Function, const TArray<FPropertyContext>& PropertyContexts)
{
	if (!Function)
	{
		GES_LOG_ERROR(TEXT("validation failed, reason=null_function"));
		return false;
	}

	TArray<FProperty*> FunctionParams;
	GetFunctionParameters(Function, FunctionParams);

	const int32 ExpectedCount = FunctionParams.Num();
	const int32 ProvidedCount = PropertyContexts.Num();
	if (ProvidedCount != ExpectedCount)
	{
		GES_LOG_WARNING(TEXT("parameter count mismatch, func=%s expected=%d actual=%d"),
		                *Function->GetName(), ExpectedCount, ProvidedCount);
		return false;
	}

	for (int32 i = 0; i < ProvidedCount; ++i)
	{
		const FProperty* ExpectedProp = FunctionParams[i];
		const FProperty* ProvidedProp = PropertyContexts[i].Property.Get();
		if (!IsParameterCompatible(ExpectedProp, ProvidedProp))
		{
			GES_LOG_WARNING(TEXT("parameter type mismatch, func=%s index=%d param=%s expected=%s actual=%s"),
			                *Function->GetName(),
			                i,
			                ExpectedProp ? *ExpectedProp->GetName() : TEXT("Null"),
			                ExpectedProp ? *ExpectedProp->GetCPPType() : TEXT("Null"),
			                ProvidedProp ? *ProvidedProp->GetCPPType() : TEXT("Null"));
			return false;
		}
	}

	return true;
}

bool FGameEventManager::IsParameterCompatible(const FProperty* ExpectedParam, const FProperty* ProvidedParam)
{
	if (!ExpectedParam || !ProvidedParam)
	{
		return false;
	}

	if (const FArrayProperty* ExpectedArray = CastField<FArrayProperty>(ExpectedParam))
	{
		const FArrayProperty* ProvidedArray = CastField<FArrayProperty>(ProvidedParam);
		return ProvidedArray && IsParameterCompatible(ExpectedArray->Inner, ProvidedArray->Inner);
	}
	if (const FSetProperty* ExpectedSet = CastField<FSetProperty>(ExpectedParam))
	{
		const FSetProperty* ProvidedSet = CastField<FSetProperty>(ProvidedParam);
		return ProvidedSet && IsParameterCompatible(ExpectedSet->ElementProp, ProvidedSet->ElementProp);
	}
	if (const FMapProperty* ExpectedMap = CastField<FMapProperty>(ExpectedParam))
	{
		const FMapProperty* ProvidedMap = CastField<FMapProperty>(ProvidedParam);
		return ProvidedMap &&
		       IsParameterCompatible(ExpectedMap->KeyProp, ProvidedMap->KeyProp) &&
		       IsParameterCompatible(ExpectedMap->ValueProp, ProvidedMap->ValueProp);
	}
	if (const FByteProperty* ExpectedByte = CastField<FByteProperty>(ExpectedParam))
	{
		if (const FEnumProperty* ProvidedEnum = CastField<FEnumProperty>(ProvidedParam))
		{
			if (ExpectedByte->Enum == nullptr || ExpectedByte->Enum == ProvidedEnum->GetEnum())
			{
				return true;
			}
		}
	}
	else if (const FEnumProperty* ExpectedEnum = CastField<FEnumProperty>(ExpectedParam))
	{
		if (const FByteProperty* ProvidedByte = CastField<FByteProperty>(ProvidedParam))
		{
			if (ProvidedByte->Enum == nullptr || ExpectedEnum->GetEnum() == ProvidedByte->Enum)
			{
				return true;
			}
		}
	}
	else if ((CastField<FFloatProperty>(ExpectedParam) && CastField<FDoubleProperty>(ProvidedParam)) ||
	         (CastField<FDoubleProperty>(ExpectedParam) && CastField<FFloatProperty>(ProvidedParam)))
	{
		// UE5 蓝图实数默认为 double，允许 C++ float 与蓝图 double 在 FunctionName 路径互通
		return true;
	}

	if (ExpectedParam->GetClass() != ProvidedParam->GetClass())
	{
		return false;
	}

	if (const FObjectProperty* ExpectedObj = CastField<FObjectProperty>(ExpectedParam))
	{
		const FObjectProperty* ProvidedObj = CastField<FObjectProperty>(ProvidedParam);
		return ProvidedObj && ProvidedObj->PropertyClass && ExpectedObj->PropertyClass &&
		       ProvidedObj->PropertyClass->IsChildOf(ExpectedObj->PropertyClass);
	}
	if (const FStructProperty* ExpectedStruct = CastField<FStructProperty>(ExpectedParam))
	{
		const FStructProperty* ProvidedStruct = CastField<FStructProperty>(ProvidedParam);
		return ProvidedStruct && ExpectedStruct->Struct == ProvidedStruct->Struct;
	}
	if (const FEnumProperty* ExpectedEnum = CastField<FEnumProperty>(ExpectedParam))
	{
		const FEnumProperty* ProvidedEnum = CastField<FEnumProperty>(ProvidedParam);
		return ProvidedEnum && ExpectedEnum->GetEnum() == ProvidedEnum->GetEnum();
	}

	return true;
}

void FGameEventManager::RemoveListenerFromEventLocked(const FEventId& EventId, const FListenerContext& Listener)
{
	FEventContext* TargetEvent = EventMap.Find(EventId);
	if (!TargetEvent)
	{
		return;
	}

	PruneStaleListenersLocked(EventId, *TargetEvent);

	for (int32 i = TargetEvent->Listeners.Num() - 1; i >= 0; --i)
	{
		if (TargetEvent->Listeners[i] == Listener)
		{
			const FListenerContext Matched = TargetEvent->Listeners[i];
			UnregisterListenerIndicesLocked(EventId, Matched);
			TargetEvent->Listeners.RemoveAt(i);
			break;
		}
	}

	if (TargetEvent->Listeners.Num() == 0 && !TargetEvent->bPinned)
	{
		EventMap.Remove(EventId);
	}
}

void FGameEventManager::AddListener(const FEventId& EventId, const FListenerContext& Listener)
{
	if (!EventId.IsValid())
	{
		GES_LOG_ERROR(TEXT("listener rejected, reason=invalid_event_id"));
		return;
	}

	if (!Listener.Receiver.IsValid())
	{
		GES_LOG_ERROR(TEXT("listener rejected, reason=invalid_receiver event=%s"), *EventId.GetName());
		return;
	}

	FListenerContext NewListener = Listener;
	bool bShouldTriggerPinned = false;
	TSharedPtr<FPinnedEventPayload> PinnedPayloadSnapshot;

	{
		FScopeLock Lock(&CriticalSection);

		if (!NewListener.IsBoundToDelegate() && !NewListener.IsBoundToLambda() && !NewListener.LinkFunction())
		{
			GES_LOG_ERROR(TEXT("listener rejected, reason=link_failed event=%s listener=%s"), *EventId.GetName(), *NewListener.ToString());
			return;
		}

		if (!EventMap.Contains(EventId))
		{
			CreateEventLocked(EventId);
		}

		FEventContext& TargetEvent = EventMap[EventId];
		if (TargetEvent.Listeners.Contains(NewListener))
		{
			GES_LOG_WARNING(TEXT("duplicate listener ignored, event=%s listener=%s"), *EventId.GetName(), *NewListener.ToString());
			return;
		}

		NewListener.ReceiverKey = FObjectKey(NewListener.Receiver.Get());
		TargetEvent.Listeners.Add(NewListener);

		FListener ListenerRecord;
		ListenerRecord.EventId = EventId;
		ListenerRecord.Listener = NewListener;
		ReceiverMap.FindOrAdd(NewListener.ReceiverKey).Add(ListenerRecord);

		if (NewListener.IsBoundToLambda() && !NewListener.FunctionName.IsEmpty())
		{
			LambdaListenerMap.Add(NewListener.FunctionName, NewListener);
		}

		if (TargetEvent.bPinned)
		{
			bShouldTriggerPinned = true;
			PinnedPayloadSnapshot = TargetEvent.PinnedPayload;
		}
	}

	// 锁外补发粘性事件，避免回调重入导致死锁
	if (bShouldTriggerPinned && NewListener.IsValid())
	{
		FDispatchListenerSnapshot Snapshot;
		Snapshot.Receiver = NewListener.Receiver;
		Snapshot.Function = NewListener.Function;
		Snapshot.PropertyDelegate = NewListener.PropertyDelegate;
		Snapshot.LambdaFunction = NewListener.LambdaFunction;

		if (PinnedPayloadSnapshot.IsValid() && PinnedPayloadSnapshot->HasValidParameters())
		{
			SendPropertyEvent(Snapshot, EventId, PinnedPayloadSnapshot->PropertyContexts);
		}
		else
		{
			SendEventInternal(Snapshot);
			GES_LOG_VERY_VERBOSE(TEXT("pinned replayed, event=%s target=%s"), *EventId.GetName(), *Snapshot.ToDebugString());
		}
	}
}

void FGameEventManager::AddListenerFunction(const FEventId& EventId, UObject* Receiver, const FString& FunctionName)
{
	if (!Receiver || FunctionName.IsEmpty())
	{
		GES_LOG_WARNING(TEXT("listener rejected, reason=invalid_args event=%s"), *EventId.GetName());
		return;
	}

	FListenerContext Listener;
	Listener.Receiver = Receiver;
	Listener.FunctionName = FunctionName;
	if (!Listener.LinkFunction())
	{
		GES_LOG_WARNING(TEXT("listener rejected, reason=function_not_found event=%s func=%s class=%s"),
		                *EventId.GetName(), *FunctionName, *Receiver->GetClass()->GetName());
		return;
	}

	AddListener(EventId, Listener);

#if WITH_EDITOR
	if (const UFunction* LinkedFunc = Listener.Function.Get())
	{
		TArray<FProperty*> FuncParams;
		GetFunctionParameters(LinkedFunc, FuncParams);
		TArray<const FProperty*> ConstParams;
		ConstParams.Reserve(FuncParams.Num());
		for (FProperty* Prop : FuncParams)
		{
			ConstParams.Add(Prop);
		}
		NotifyNativeEventSignature(EventId.GetName(), ConstParams);
	}
#endif
}

void FGameEventManager::RemoveListener(const FEventId& EventId, const FListenerContext& Listener)
{
	FScopeLock Lock(&CriticalSection);
	RemoveListenerFromEventLocked(EventId, Listener);
}

void FGameEventManager::RemoveListener(const FEventId& EventId, UObject* Receiver, const FString& FunctionName)
{
	if (!Receiver || FunctionName.IsEmpty())
	{
		return;
	}

	FListenerContext Listener;
	Listener.Receiver = Receiver;
	Listener.FunctionName = FunctionName;
	Listener.LinkFunction();
	RemoveListener(EventId, Listener);
}

void FGameEventManager::RemoveAllListenersForReceiver(const FEventId& EventId, const UObject* Receiver)
{
	if (!Receiver)
	{
		return;
	}

	FScopeLock Lock(&CriticalSection);
	if (!EventMap.Contains(EventId))
	{
		return;
	}

	TSet<FEventId> EventsToProcess;
	EventsToProcess.Add(EventId);
	RemoveListenersForReceiverInternal(Receiver, &EventsToProcess);
}

void FGameEventManager::RemoveLambdaListener(const FEventId& EventId, const FString& LambdaListenerId)
{
	if (LambdaListenerId.IsEmpty())
	{
		return;
	}

	FScopeLock Lock(&CriticalSection);
	FListenerContext* LambdaListener = LambdaListenerMap.Find(LambdaListenerId);
	if (!LambdaListener)
	{
		return;
	}

	const FListenerContext ListenerToRemove = *LambdaListener;
	LambdaListenerMap.Remove(LambdaListenerId);
	RemoveListenerFromEventLocked(EventId, ListenerToRemove);
}

bool FGameEventManager::SendEvent(const FEventContext& EventContext)
{
	return DispatchEventInternal(
		EventContext.EventId,
		EventContext.WorldContext,
		EventContext.bPinned,
		EventContext.PropertyContexts,
		EventContext.SpecificTarget);
}

bool FGameEventManager::DispatchEventInternal(const FEventId& EventId, UObject* WorldContext, const bool bPinned, const TArray<FPropertyContext>& PropertyContexts, const FListenerContext* SpecificTarget)
{
	if (!EventId.IsValid())
	{
		return false;
	}

	// 8 个以内监听者走栈上 InlineAllocator + 轻量快照，消除热路径每事件堆分配、FunctionName 拷贝与 TFunction 克隆
	TArray<FDispatchListenerSnapshot, TInlineAllocator<8>> ListenersSnapshot;
	TSharedPtr<FPinnedEventPayload> PinnedSnapshot;
	bool bHasSpecificTarget = false;
	FDispatchListenerSnapshot SpecificTargetSnapshot;

	{
		FScopeLock Lock(&CriticalSection);

		FEventContext* TargetEvent = EventMap.Find(EventId);
		if (!TargetEvent)
		{
			if (!bPinned && (!SpecificTarget || !SpecificTarget->IsValid()))
			{
				return true;
			}

			CreateEventLocked(EventId, bPinned);
			TargetEvent = EventMap.Find(EventId);
		}

		TargetEvent->bPinned = bPinned;
		TargetEvent->PropertyContexts.Empty();

		if (bPinned)
		{
			TargetEvent->PinnedPayload = FPinnedEventPayload::Create(PropertyContexts);
			// 仅记录关卡级对象的所属 World；GameInstance 级全局粘性事件置空以跨关保留
			TargetEvent->PinnedWorld = (WorldContext && !WorldContext->IsA<UGameInstance>())
				? WorldContext->GetWorld()
				: nullptr;
			PinnedSnapshot = TargetEvent->PinnedPayload;
		}
		else
		{
			TargetEvent->PinnedPayload.Reset();
			TargetEvent->PinnedWorld.Reset();
		}

		if (SpecificTarget && SpecificTarget->IsValid())
		{
			bHasSpecificTarget = true;
			SpecificTargetSnapshot.Receiver = SpecificTarget->Receiver;
			SpecificTargetSnapshot.Function = SpecificTarget->Function;
			SpecificTargetSnapshot.PropertyDelegate = SpecificTarget->PropertyDelegate;
			SpecificTargetSnapshot.LambdaFunction = SpecificTarget->LambdaFunction;
		}

		PruneStaleListenersLocked(EventId, *TargetEvent);

		ListenersSnapshot.Reserve(TargetEvent->Listeners.Num());
		for (const FListenerContext& Listener : TargetEvent->Listeners)
		{
			FDispatchListenerSnapshot& Snap = ListenersSnapshot.Emplace_GetRef();
			Snap.Receiver = Listener.Receiver;
			Snap.Function = Listener.Function;
			Snap.PropertyDelegate = Listener.PropertyDelegate;
			Snap.LambdaFunction = Listener.LambdaFunction;
		}

		if (TargetEvent->Listeners.Num() == 0)
		{
			if (!TargetEvent->bPinned)
			{
				EventMap.Remove(EventId);
			}
			if (!bHasSpecificTarget)
			{
				return true;
			}
		}
	}

	// 锁外派发，避免回调内增删监听或重入 SendEvent 引发死锁与迭代器失效
	const TArray<FPropertyContext>& DispatchParams = PinnedSnapshot.IsValid()
		? PinnedSnapshot->PropertyContexts
		: PropertyContexts;

	if (bHasSpecificTarget)
	{
		if (SpecificTargetSnapshot.IsValid())
		{
			if (DispatchParams.Num() > 0)
			{
				SendPropertyEvent(SpecificTargetSnapshot, EventId, DispatchParams);
			}
			else
			{
				SendEventInternal(SpecificTargetSnapshot);
			}
		}
		return true;
	}

	for (const FDispatchListenerSnapshot& Listener : ListenersSnapshot)
	{
		if (!Listener.IsValid())
		{
			continue;
		}

		if (DispatchParams.Num() > 0)
		{
			SendPropertyEvent(Listener, EventId, DispatchParams);
		}
		else
		{
			SendEventInternal(Listener);
			GES_LOG_VERY_VERBOSE(TEXT("dispatched, event=%s target=%s"), *EventId.GetName(), *Listener.ToDebugString());
		}
	}

	return true;
}

void FGameEventManager::SendEventInternal(const FDispatchListenerSnapshot& Listener)
{
	static const TArray<FPropertyContext> EmptyParams;

	if (UFunction* Func = Listener.Function.Get())
	{
		if (!ValidateFunctionParameters(Func, EmptyParams))
		{
			return;
		}
		if (UObject* ReceiverObj = Listener.Receiver.Get())
		{
			ReceiverObj->ProcessEvent(Func, nullptr);
		}
	}
	else if (Listener.LambdaFunction.IsValid())
	{
		(*Listener.LambdaFunction)(EmptyParams);
	}
	else if (Listener.PropertyDelegate.IsBound())
	{
		Listener.PropertyDelegate.Execute(EmptyParams);
	}
}

void FGameEventManager::SendPropertyEvent(const FDispatchListenerSnapshot& Listener, const FEventId& EventId, const TArray<FPropertyContext>& PropertyContexts)
{
	if (UFunction* Func = Listener.Function.Get())
	{
		SendFunctionEvent(Listener.Receiver.Get(), Func, PropertyContexts);
		GES_LOG_VERY_VERBOSE(TEXT("dispatched, event=%s target=%s"), *EventId.GetName(), *Listener.ToDebugString());
		return;
	}

	if (Listener.LambdaFunction.IsValid())
	{
		(*Listener.LambdaFunction)(PropertyContexts);
		GES_LOG_VERY_VERBOSE(TEXT("dispatched, event=%s target=%s"), *EventId.GetName(), *Listener.ToDebugString());
		return;
	}

	if (Listener.PropertyDelegate.IsBound())
	{
		Listener.PropertyDelegate.Execute(PropertyContexts);
		GES_LOG_VERY_VERBOSE(TEXT("dispatched, event=%s target=%s"), *EventId.GetName(), *Listener.ToDebugString());
	}
}

void FGameEventManager::SendFunctionEvent(UObject* ReceiverObj, UFunction* Func, const TArray<FPropertyContext>& PropertyContexts)
{
	if (!Func || !ReceiverObj || !ValidateFunctionParameters(Func, PropertyContexts))
	{
		return;
	}

	if (Func->ParmsSize == 0)
	{
		ReceiverObj->ProcessEvent(Func, nullptr);
		return;
	}

	// 小参数（<= 256 字节）走栈缓冲，消除高频 FunctionName 派发的 Malloc/Free 开销
	alignas(16) uint8 StackParamsBuffer[256];
	const bool bUseHeap = Func->ParmsSize > sizeof(StackParamsBuffer);
	uint8* ParamsBuffer = bUseHeap ? static_cast<uint8*>(FMemory::Malloc(Func->ParmsSize, 16)) : StackParamsBuffer;
	FMemory::Memzero(ParamsBuffer, Func->ParmsSize);

	for (TFieldIterator<FProperty> PropIt(Func); PropIt && (PropIt->PropertyFlags & CPF_Parm); ++PropIt)
	{
		PropIt->InitializeValue_InContainer(ParamsBuffer);
	}

	TArray<FProperty*> Params;
	GetFunctionParameters(Func, Params);
	ProcessFunctionParameters(Params, PropertyContexts, ParamsBuffer);

	ReceiverObj->ProcessEvent(Func, ParamsBuffer);

	for (TFieldIterator<FProperty> PropIt(Func); PropIt && (PropIt->PropertyFlags & CPF_Parm); ++PropIt)
	{
		PropIt->DestroyValue_InContainer(ParamsBuffer);
	}
	if (bUseHeap)
	{
		FMemory::Free(ParamsBuffer);
	}
}

void FGameEventManager::ProcessFunctionParameters(const TArray<FProperty*>& Params, const TArray<FPropertyContext>& PropertyContexts, uint8* ParamsBuffer)
{
	for (int32 ParamIndex = 0; ParamIndex < Params.Num(); ++ParamIndex)
	{
		if (ParamIndex >= PropertyContexts.Num() || !PropertyContexts[ParamIndex].IsValid())
		{
			continue;
		}

		FProperty* DestProperty = Params[ParamIndex];
		const FPropertyContext& PropertyContext = PropertyContexts[ParamIndex];
		if (DestProperty->GetClass() == PropertyContext.Property->GetClass())
		{
			CopyPropertyByType(DestProperty, PropertyContext, ParamsBuffer);
		}
		else
		{
			HandleCompatiblePropertyTypes(DestProperty, PropertyContext, ParamsBuffer);
		}
	}
}

void FGameEventManager::CopyPropertyByType(const FProperty* DestProperty, const FPropertyContext& PropertyContext, uint8* ParamsBuffer)
{
	void* DestPtr = ParamsBuffer + DestProperty->GetOffset_ForUFunction();

	if (const FMapProperty* SrcMapProp = CastField<FMapProperty>(PropertyContext.Property.Get()))
	{
		CopyMapProperty(SrcMapProp, CastFieldChecked<FMapProperty>(DestProperty), PropertyContext.PropertyPtr, DestPtr);
	}
	else if (const FSetProperty* SrcSetProp = CastField<FSetProperty>(PropertyContext.Property.Get()))
	{
		CopySetProperty(SrcSetProp, CastFieldChecked<FSetProperty>(DestProperty), PropertyContext.PropertyPtr, DestPtr);
	}
	else if (const FArrayProperty* SrcArrayProp = CastField<FArrayProperty>(PropertyContext.Property.Get()))
	{
		CopyArrayProperty(SrcArrayProp, CastFieldChecked<FArrayProperty>(DestProperty), PropertyContext.PropertyPtr, DestPtr);
	}
	else
	{
		DestProperty->CopyCompleteValue(DestPtr, PropertyContext.PropertyPtr);
	}
}

void FGameEventManager::CopyMapProperty(const FMapProperty* SrcMapProp, const FMapProperty* DestMapProp, const void* SrcPtr, void* DestPtr)
{
	FScriptMapHelper SrcMapHelper(SrcMapProp, SrcPtr);
	FScriptMapHelper DestMapHelper(DestMapProp, DestPtr);
	DestMapHelper.EmptyValues();

	if (SrcMapHelper.Num() == 0)
	{
		return;
	}

	for (int32 SparseIndex = 0; SparseIndex < SrcMapHelper.GetMaxIndex(); ++SparseIndex)
	{
		if (!SrcMapHelper.IsValidIndex(SparseIndex))
		{
			continue;
		}

		const int32 NewIndex = DestMapHelper.AddUninitializedValue();
		uint8* DestKey = DestMapHelper.GetKeyPtr(NewIndex);
		DestMapProp->KeyProp->InitializeValue(DestKey);
		DestMapProp->KeyProp->CopyCompleteValue(DestKey, SrcMapHelper.GetKeyPtr(SparseIndex));

		uint8* DestValue = DestMapHelper.GetValuePtr(NewIndex);
		DestMapProp->ValueProp->InitializeValue(DestValue);
		DestMapProp->ValueProp->CopyCompleteValue(DestValue, SrcMapHelper.GetValuePtr(SparseIndex));
	}

	DestMapHelper.Rehash();
}

void FGameEventManager::CopySetProperty(const FSetProperty* SrcSetProp, const FSetProperty* DestSetProp, const void* SrcPtr, void* DestPtr)
{
	FScriptSetHelper SrcSetHelper(SrcSetProp, SrcPtr);
	FScriptSetHelper DestSetHelper(DestSetProp, DestPtr);
	DestSetHelper.EmptyElements();

	if (SrcSetHelper.Num() == 0)
	{
		return;
	}

	for (int32 SparseIndex = 0; SparseIndex < SrcSetHelper.GetMaxIndex(); ++SparseIndex)
	{
		if (!SrcSetHelper.IsValidIndex(SparseIndex))
		{
			continue;
		}

		const int32 NewIndex = DestSetHelper.AddUninitializedValue();
		uint8* DestElement = DestSetHelper.GetElementPtr(NewIndex);
		DestSetProp->ElementProp->InitializeValue(DestElement);
		DestSetProp->ElementProp->CopyCompleteValue(DestElement, SrcSetHelper.GetElementPtr(SparseIndex));
	}

	DestSetHelper.Rehash();
}

void FGameEventManager::CopyArrayProperty(const FArrayProperty* SrcArrayProp, const FArrayProperty* DestArrayProp, const void* SrcPtr, void* DestPtr)
{
	if (SrcArrayProp->Inner->SameType(DestArrayProp->Inner))
	{
		DestArrayProp->CopyCompleteValue(DestPtr, SrcPtr);
		return;
	}

	FScriptArrayHelper SrcHelper(SrcArrayProp, SrcPtr);
	FScriptArrayHelper DestHelper(DestArrayProp, DestPtr);
	const int32 Num = SrcHelper.Num();
	DestHelper.Resize(Num);
	for (int32 i = 0; i < Num; ++i)
	{
		DestArrayProp->Inner->CopyCompleteValue(DestHelper.GetRawPtr(i), SrcHelper.GetRawPtr(i));
	}
}

void FGameEventManager::HandleCompatiblePropertyTypes(FProperty* DestProperty, const FPropertyContext& PropertyContext, uint8* ParamsBuffer)
{
	const FProperty* SrcProp = PropertyContext.Property.Get();
	if (const FStructProperty* StructProp = CastField<FStructProperty>(SrcProp))
	{
		CopyStructProperty(DestProperty, StructProp, PropertyContext.PropertyPtr, ParamsBuffer);
	}
	else if (const FObjectProperty* ObjProp = CastField<FObjectProperty>(SrcProp))
	{
		CopyObjectProperty(DestProperty, ObjProp, PropertyContext.PropertyPtr, ParamsBuffer);
	}
	else if (const FByteProperty* ByteProp = CastField<FByteProperty>(SrcProp))
	{
		CopyByteToEnumProperty(DestProperty, ByteProp, PropertyContext.PropertyPtr, ParamsBuffer);
	}
	else if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(SrcProp))
	{
		CopyEnumToByteProperty(DestProperty, EnumProp, PropertyContext.PropertyPtr, ParamsBuffer);
	}
	else if (CastField<FFloatProperty>(SrcProp) || CastField<FDoubleProperty>(SrcProp))
	{
		CopyFloatDoubleProperty(DestProperty, SrcProp, PropertyContext.PropertyPtr, ParamsBuffer);
	}
}

void FGameEventManager::CopyStructProperty(FProperty* DestProperty, const FStructProperty* StructProp, const void* SrcPtr, uint8* ParamsBuffer)
{
	if (const FStructProperty* DestStructProp = CastField<FStructProperty>(DestProperty);
	    DestStructProp && DestStructProp->Struct == StructProp->Struct)
	{
		DestStructProp->CopyCompleteValue(ParamsBuffer + DestStructProp->GetOffset_ForUFunction(), SrcPtr);
	}
}

void FGameEventManager::CopyObjectProperty(FProperty* DestProperty, const FObjectProperty* ObjProp, const void* SrcPtr, uint8* ParamsBuffer)
{
	if (const FObjectProperty* DestObjProp = CastField<FObjectProperty>(DestProperty))
	{
		UObject* ObjectValue = ObjProp->GetObjectPropertyValue(SrcPtr);
		if (!ObjectValue || ObjectValue->IsA(DestObjProp->PropertyClass))
		{
			DestObjProp->SetObjectPropertyValue(ParamsBuffer + DestObjProp->GetOffset_ForUFunction(), ObjectValue);
		}
	}
}

void FGameEventManager::CopyByteToEnumProperty(FProperty* DestProperty, const FByteProperty* ByteProp, const void* SrcPtr, uint8* ParamsBuffer)
{
	if (const FEnumProperty* DestEnumProp = CastField<FEnumProperty>(DestProperty))
	{
		if (const FNumericProperty* UnderlyingProp = DestEnumProp->GetUnderlyingProperty())
		{
			const uint64 SourceValue = ByteProp->GetPropertyValue(SrcPtr);
			UnderlyingProp->SetIntPropertyValue(ParamsBuffer + DestEnumProp->GetOffset_ForUFunction(), SourceValue);
		}
	}
}

void FGameEventManager::CopyEnumToByteProperty(FProperty* DestProperty, const FEnumProperty* EnumProp, const void* SrcPtr, uint8* ParamsBuffer)
{
	if (const FByteProperty* DestByteProp = CastField<FByteProperty>(DestProperty))
	{
		if (const FNumericProperty* UnderlyingProp = EnumProp->GetUnderlyingProperty())
		{
			const uint64 SourceValue = UnderlyingProp->GetUnsignedIntPropertyValue(SrcPtr);
			DestByteProp->SetPropertyValue(ParamsBuffer + DestByteProp->GetOffset_ForUFunction(), static_cast<uint8>(SourceValue));
		}
	}
}

void FGameEventManager::CopyFloatDoubleProperty(FProperty* DestProperty, const FProperty* SrcProp, const void* SrcPtr, uint8* ParamsBuffer)
{
	void* DestPtr = ParamsBuffer + DestProperty->GetOffset_ForUFunction();
	if (const FFloatProperty* SrcFloat = CastField<FFloatProperty>(SrcProp))
	{
		if (const FDoubleProperty* DestDouble = CastField<FDoubleProperty>(DestProperty))
		{
			DestDouble->SetPropertyValue(DestPtr, static_cast<double>(SrcFloat->GetPropertyValue(SrcPtr)));
		}
	}
	else if (const FDoubleProperty* SrcDouble = CastField<FDoubleProperty>(SrcProp))
	{
		if (const FFloatProperty* DestFloat = CastField<FFloatProperty>(DestProperty))
		{
			DestFloat->SetPropertyValue(DestPtr, static_cast<float>(SrcDouble->GetPropertyValue(SrcPtr)));
		}
	}
}

bool FGameEventManager::HasEvent(const FEventId& EventId)
{
	FScopeLock Lock(&CriticalSection);
	return EventMap.Contains(EventId);
}

int32 FGameEventManager::GetEventListenerCount(const FEventId& EventId)
{
	FScopeLock Lock(&CriticalSection);
	const FEventContext* EventContext = EventMap.Find(EventId);
	return EventContext ? EventContext->Listeners.Num() : 0;
}

void FGameEventManager::UnpinEvent(const FEventId& EventId)
{
	FScopeLock Lock(&CriticalSection);

	FEventContext* TargetEvent = EventMap.Find(EventId);
	if (!TargetEvent || !TargetEvent->bPinned)
	{
		return;
	}

	TargetEvent->bPinned = false;
	TargetEvent->PinnedPayload.Reset();
	TargetEvent->PinnedWorld.Reset();
	TargetEvent->PropertyContexts.Empty();

	if (TargetEvent->Listeners.Num() == 0)
	{
		EventMap.Remove(EventId);
	}
}

int32 FGameEventManager::RemoveListenersForReceiverInternal(const UObject* Receiver, const TSet<FEventId>* EventsToProcess)
{
	const FObjectKey ReceiverKey(Receiver);
	int32 TotalRemovedCount = 0;
	TSet<FEventId> EventsToCheck;

	if (EventsToProcess && EventsToProcess->Num() > 0)
	{
		for (const FEventId& EventId : *EventsToProcess)
		{
			FEventContext* TargetEvent = EventMap.Find(EventId);
			if (!TargetEvent)
			{
				continue;
			}

			if (PruneStaleListenersLocked(EventId, *TargetEvent) > 0)
			{
				EventsToCheck.Add(EventId);
			}

			for (int32 i = TargetEvent->Listeners.Num() - 1; i >= 0; --i)
			{
				const FListenerContext& CurrentListener = TargetEvent->Listeners[i];
				if (CurrentListener.Receiver.Get() == Receiver)
				{
					if (CurrentListener.IsBoundToLambda() && !CurrentListener.FunctionName.IsEmpty())
					{
						LambdaListenerMap.Remove(CurrentListener.FunctionName);
					}
					TargetEvent->Listeners.RemoveAt(i);
					++TotalRemovedCount;
					EventsToCheck.Add(EventId);
				}
			}
		}

		if (TArray<FListener>* Contexts = ReceiverMap.Find(ReceiverKey))
		{
			for (int32 j = Contexts->Num() - 1; j >= 0; --j)
			{
				if (EventsToProcess->Contains((*Contexts)[j].EventId))
				{
					Contexts->RemoveAt(j);
				}
			}
			if (Contexts->Num() == 0)
			{
				ReceiverMap.Remove(ReceiverKey);
			}
		}
	}
	else
	{
		const TArray<FListener>* FoundContexts = ReceiverMap.Find(ReceiverKey);
		if (!FoundContexts)
		{
			return 0;
		}

		const TArray<FListener> Contexts = *FoundContexts;
		for (const FListener& Context : Contexts)
		{
			FEventContext* TargetEvent = EventMap.Find(Context.EventId);
			if (!TargetEvent)
			{
				continue;
			}

			for (int32 i = TargetEvent->Listeners.Num() - 1; i >= 0; --i)
			{
				const FListenerContext& CurrentListener = TargetEvent->Listeners[i];
				if (CurrentListener.Receiver.Get() == Receiver && CurrentListener == Context.Listener)
				{
					if (CurrentListener.IsBoundToLambda() && !CurrentListener.FunctionName.IsEmpty())
					{
						LambdaListenerMap.Remove(CurrentListener.FunctionName);
					}
					TargetEvent->Listeners.RemoveAt(i);
					++TotalRemovedCount;
					EventsToCheck.Add(Context.EventId);
					break;
				}
			}
		}

		ReceiverMap.Remove(ReceiverKey);
	}

	for (const FEventId& EventId : EventsToCheck)
	{
		if (FEventContext* TargetEvent = EventMap.Find(EventId);
		    TargetEvent && TargetEvent->Listeners.Num() == 0 && !TargetEvent->bPinned)
		{
			EventMap.Remove(EventId);
		}
	}

	return TotalRemovedCount;
}

void FGameEventManager::RemoveAllListenersForReceiver(const UObject* Receiver)
{
	if (!Receiver)
	{
		return;
	}

	FScopeLock Lock(&CriticalSection);
	RemoveListenersForReceiverInternal(Receiver, nullptr);
}

void FGameEventManager::CreateEventLocked(const FEventId& EventId, const bool bPinned)
{
	if (EventMap.Contains(EventId))
	{
		return;
	}

	FEventContext NewEvent;
	NewEvent.EventId = EventId;
	NewEvent.bPinned = bPinned;
	EventMap.Add(EventId, MoveTemp(NewEvent));
}
