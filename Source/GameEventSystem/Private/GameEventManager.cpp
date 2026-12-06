#include "GameEventManager.h"
#include "GameEventTypes.h"
#include "Logger.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"

FCriticalSection FGameEventManager::SingletonCriticalSection;
TSharedPtr<FGameEventManager> FGameEventManager::PrivateDefaultManager = nullptr;

FGameEventManager::FGameEventManager() : LambdaListenerIdCounter(1)
{
}

FGameEventManager::~FGameEventManager()
{
	Clear();
}

TSharedPtr<FGameEventManager> FGameEventManager::Get()
{
	FScopeLock Lock(&SingletonCriticalSection);
	if (!PrivateDefaultManager.IsValid())
	{
		PrivateDefaultManager = MakeShared<FGameEventManager>();
		GES_LOG_DISPLAY(TEXT("GameEventManager instance created successfully, hash: 0x%08X"), GetTypeHash(PrivateDefaultManager));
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

	const int32 EventCount = EventMap.Num();
	const int32 ReceiverCount = ReceiverMap.Num();
	const int32 LambdaListenerCount = LambdaListenerMap.Num();

	EventMap.Empty();
	ReceiverMap.Empty();
	LambdaListenerMap.Empty();
	LambdaListenerIdCounter.store(1);

	GES_LOG_DISPLAY(TEXT("GameEventManager cleanup completed - cleared %d events, %d receivers, %d LambdaListeners"), EventCount, ReceiverCount, LambdaListenerCount);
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

#pragma region "static"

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
		GES_LOG_ERROR(TEXT("Function is null"));
		return false;
	}

	TArray<FProperty*> FunctionParams;
	GetFunctionParameters(Function, FunctionParams);

	const FString FunctionName = Function->GetName();
	const int32 ExpectedParamCount = FunctionParams.Num();
	const int32 ProvidedParamCount = PropertyContexts.Num();

	if (ProvidedParamCount != ExpectedParamCount)
	{
		GES_LOG_WARNING(TEXT("Event[%s] - Parameter count mismatch: expected %d, but got %d."),
		                *FunctionName,
		                ExpectedParamCount,
		                ProvidedParamCount);
		return false;
	}

	for (int32 i = 0; i < ProvidedParamCount; ++i)
	{
		const FProperty* ExpectedProperty = FunctionParams[i];
		const FProperty* ProvidedProperty = PropertyContexts[i].Property.Get();

		if (!IsParameterCompatible(ExpectedProperty, ProvidedProperty))
		{
			const FString ExpectedTypeName = ExpectedProperty ? ExpectedProperty->GetCPPType() : TEXT("Null");
			const FString ProvidedTypeName = ProvidedProperty ? ProvidedProperty->GetCPPType() : TEXT("Null");
			GES_LOG_WARNING(TEXT("Event[%s] - Parameter[%d] ('%s') type mismatch. Expected compatible with '%s', but got '%s'."),
			                *FunctionName,
			                i,
			                ExpectedProperty ? *ExpectedProperty->GetName() : TEXT("Null"),
			                *ExpectedTypeName,
			                *ProvidedTypeName);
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
		if (const FArrayProperty* ProvidedArray = CastField<FArrayProperty>(ProvidedParam))
		{
			return IsParameterCompatible(ExpectedArray->Inner, ProvidedArray->Inner);
		}
		return false;
	}
	else if (const FSetProperty* ExpectedSet = CastField<FSetProperty>(ExpectedParam))
	{
		if (const FSetProperty* ProvidedSet = CastField<FSetProperty>(ProvidedParam))
		{
			return IsParameterCompatible(ExpectedSet->ElementProp, ProvidedSet->ElementProp);
		}
		return false;
	}
	else if (const FMapProperty* ExpectedMap = CastField<FMapProperty>(ExpectedParam))
	{
		if (const FMapProperty* ProvidedMap = CastField<FMapProperty>(ProvidedParam))
		{
			return IsParameterCompatible(ExpectedMap->KeyProp, ProvidedMap->KeyProp) &&
			       IsParameterCompatible(ExpectedMap->ValueProp, ProvidedMap->ValueProp);
		}
		return false;
	}
	else if (const FByteProperty* ExpectedByte = CastField<FByteProperty>(ExpectedParam))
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

	if (ExpectedParam->GetClass() == ProvidedParam->GetClass())
	{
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

	return false;
}

void FGameEventManager::RemoveListenerFromEvent(const FEventId& EventId, const FListenerContext& Listener)
{
	FEventContext* TargetEvent = EventMap.Find(EventId);
	if (!TargetEvent)
	{
		return;
	}

	for (int32 i = TargetEvent->Listeners.Num() - 1; i >= 0; --i)
	{
		const FListenerContext& CurrentListener = TargetEvent->Listeners[i];

		if (!CurrentListener.Receiver.IsValid())
		{
			if (CurrentListener.LambdaFunction != nullptr && !CurrentListener.FunctionName.IsEmpty())
			{
				LambdaListenerMap.Remove(CurrentListener.FunctionName);
			}
			TargetEvent->Listeners.RemoveAt(i);
			continue;
		}

		if (CurrentListener == Listener)
		{
			if (CurrentListener.IsBoundToLambda() && !CurrentListener.FunctionName.IsEmpty())
			{
				LambdaListenerMap.Remove(CurrentListener.FunctionName);
			}

			if (UObject* ReceiverObj = CurrentListener.Receiver.Get())
			{
				const FObjectKey ReceiverKey(ReceiverObj);
				if (TArray<FListener>* Contexts = ReceiverMap.Find(ReceiverKey))
				{
					for (int32 j = Contexts->Num() - 1; j >= 0; --j)
					{
						const FListener& Context = (*Contexts)[j];
						if (Context.EventId == EventId && Context.Listener == CurrentListener)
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
			}

			TargetEvent->Listeners.RemoveAt(i);
			break;
		}
	}

	if (TargetEvent->Listeners.Num() == 0 && !TargetEvent->bPinned)
	{
		EventMap.Remove(EventId);
	}
}

#pragma endregion "static"

#pragma region "Listener"

#pragma region "Add"
void FGameEventManager::AddListener(const FEventId& EventId, const FListenerContext& Listener)
{
	if (!EventId.IsValid())
	{
		GES_LOG_ERROR(TEXT("Event[%s] - Cannot add listener - EventId is invalid"), *EventId.GetName());
		return;
	}

	if (!Listener.Receiver.IsValid())
	{
		GES_LOG_ERROR(TEXT("Event[%s] - Cannot add listener - Receiver object is invalid"), *EventId.GetName());
		return;
	}

	FListenerContext NewListener = Listener;
	bool bShouldTriggerPinned = false;
	TSharedPtr<FPinnedEventPayload> PinnedPayloadSnapshot;

	{
		FScopeLock Lock(&CriticalSection);

		if (!NewListener.IsBoundToDelegate() && !NewListener.IsBoundToLambda())
		{
			if (!NewListener.LinkFunction())
			{
				GES_LOG_ERROR(TEXT("Event[%s] - Listener registration failed - Cannot link function: %s"),
				              *EventId.GetName(),
				              *NewListener.ToString());
				return;
			}
		}

		if (!EventMap.Contains(EventId))
		{
			CreateEventLocked(EventId);
		}

		FEventContext& TargetEvent = EventMap[EventId];

		if (TargetEvent.Listeners.Contains(NewListener))
		{
			GES_LOG_WARNING(TEXT("Event[%s] - Listener already exists, skipping duplicate registration: %s"),
			                *EventId.GetName(),
			                *NewListener.ToString());
			return;
		}

		TargetEvent.Listeners.Add(NewListener);

		FListener ListenerRecord;
		ListenerRecord.EventId = EventId;
		ListenerRecord.Listener = NewListener;

		const FObjectKey ReceiverKey(NewListener.Receiver.Get());
		ReceiverMap.FindOrAdd(ReceiverKey).Add(ListenerRecord);

		if (NewListener.IsBoundToLambda() && !NewListener.FunctionName.IsEmpty())
		{
			LambdaListenerMap.Add(NewListener.FunctionName, NewListener);
		}

		GES_LOG_DISPLAY(TEXT("Event[%s] - Listener registered successfully -> %s"), *EventId.GetName(), *NewListener.ToString());

		if (TargetEvent.bPinned)
		{
			bShouldTriggerPinned = true;
			PinnedPayloadSnapshot = TargetEvent.PinnedPayload;
		}
	}

	// Dispatch pinned event outside the lock so callbacks can safely mutate listeners or unpin.
	if (bShouldTriggerPinned && NewListener.IsValid())
	{
		GES_LOG_DISPLAY(TEXT("Event[%s] - Pinned event detected, preparing to send to new listener"), *EventId.GetName());

		if (PinnedPayloadSnapshot.IsValid() && PinnedPayloadSnapshot->HasValidParameters())
		{
			SendPropertyEvent(&NewListener, EventId, PinnedPayloadSnapshot->PropertyContexts);
		}
		else
		{
			SendEventInternal(&NewListener);
			GES_LOG_DISPLAY(TEXT("Event[%s] -Triggered successfully -> %s"), *EventId.GetName(), *NewListener.ToString());
		}
	}
}

void FGameEventManager::AddListenerFunction(const FEventId& EventId, UObject* Receiver, const FString& FunctionName)
{
	if (!Receiver || FunctionName.IsEmpty())
	{
		GES_LOG_WARNING(TEXT("Event[%s] - AddListenerFunction Failed"), *EventId.GetName());
		return;
	}

	FListenerContext Listener;
	Listener.Receiver = Receiver;
	Listener.FunctionName = FunctionName;

	if (Listener.LinkFunction())
	{
		AddListener(EventId, Listener);
	}
	else
	{
		GES_LOG_WARNING(TEXT("Event[%s] Failed to find function '%s' in object '%s'"),
		                *EventId.GetName(),
		                *FunctionName,
		                *Receiver->GetClass()->GetName());
	}
}

#pragma endregion

void FGameEventManager::RemoveListener(const FEventId& EventId, const FListenerContext& Listener)
{
	FScopeLock Lock(&CriticalSection);

	FEventContext* TargetEvent = EventMap.Find(EventId);
	if (!TargetEvent)
	{
		GES_LOG_WARNING(TEXT("Event[%s] - Attempting to remove listener from non-existent event"), *EventId.GetName());
		return;
	}

	const int32 OriginalListenerCount = TargetEvent->Listeners.Num();
	int32 RemovedCount = 0;
	int32 InvalidRemovedCount = 0;

	for (int32 i = OriginalListenerCount - 1; i >= 0; --i)
	{
		const FListenerContext& CurrentListener = TargetEvent->Listeners[i];

		if (!CurrentListener.Receiver.IsValid())
		{
			if (CurrentListener.LambdaFunction != nullptr && !CurrentListener.FunctionName.IsEmpty())
			{
				LambdaListenerMap.Remove(CurrentListener.FunctionName);
			}
			TargetEvent->Listeners.RemoveAt(i);
			InvalidRemovedCount++;
			GES_LOG_DISPLAY(TEXT("Event[%s] - Cleaning up invalid listener, index: %d"), *EventId.GetName(), i);
			continue;
		}

		if (CurrentListener == Listener)
		{
			const FListenerContext MatchedListener = CurrentListener;
			TargetEvent->Listeners.RemoveAt(i);
			RemovedCount++;

			if (UObject* ReceiverObj = MatchedListener.Receiver.Get())
			{
				const FObjectKey ReceiverKey(ReceiverObj);
				if (TArray<FListener>* Contexts = ReceiverMap.Find(ReceiverKey))
				{
					for (int32 j = Contexts->Num() - 1; j >= 0; --j)
					{
						const FListener& Context = (*Contexts)[j];
						if (Context.EventId == EventId && Context.Listener == MatchedListener)
						{
							Contexts->RemoveAt(j);
							break;
						}
					}

					if (Contexts->Num() == 0)
					{
						ReceiverMap.Remove(ReceiverKey);
						GES_LOG_DISPLAY(TEXT("Event[%s] All listeners for receiver [%s] have been removed, cleaning from mapping table"), *EventId.GetName(), *ReceiverObj->GetName());
					}
				}
			}

			if (MatchedListener.IsBoundToLambda() && !MatchedListener.FunctionName.IsEmpty())
			{
				LambdaListenerMap.Remove(MatchedListener.FunctionName);
			}

			GES_LOG_DISPLAY(TEXT("Event[%s] Listener removed successfully -> %s"), *EventId.GetName(), *MatchedListener.ToString());
			break;
		}
	}

	if (RemovedCount > 0)
	{
		GES_LOG_DISPLAY(TEXT("Event[%s] - Listener removal completed - Removed %d target listeners, cleaned %d invalid listeners, current count: %d"),
		                *EventId.GetName(), RemovedCount, InvalidRemovedCount, TargetEvent->Listeners.Num());
	}
	else if (InvalidRemovedCount > 0)
	{
		GES_LOG_DISPLAY(TEXT("Event[%s] - Cleaned %d invalid listeners, but target listener not found"), *EventId.GetName(), InvalidRemovedCount);
	}
	else
	{
		GES_LOG_WARNING(TEXT("Event[%s] - Listener to remove not found in [%s]"), *EventId.GetName(), *Listener.ToString());
	}

	if (TargetEvent->Listeners.Num() == 0 && !TargetEvent->bPinned)
	{
		EventMap.Remove(EventId);
		GES_LOG_DISPLAY(TEXT("Event[%s] - No listeners remaining, event deleted"), *EventId.GetName());
	}
}

void FGameEventManager::RemoveListener(const FEventId& EventId, UObject* Receiver, const FString& FunctionName)
{
	if (!Receiver || FunctionName.IsEmpty())
	{
		GES_LOG_WARNING(TEXT("Event[%s] - Invalid receiver or function name"), *EventId.GetName());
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
		GES_LOG_WARNING(TEXT("Event[%s] - Receiver cannot be null"), *EventId.GetName());
		return;
	}

	FScopeLock Lock(&CriticalSection);

	if (!EventMap.Contains(EventId))
	{
		GES_LOG_WARNING(TEXT("Event[%s] - Event does not exist"), *EventId.GetName());
		return;
	}

	TSet<FEventId> EventsToProcess;
	EventsToProcess.Add(EventId);

	const int32 RemovedCount = RemoveListenersForReceiverInternal(Receiver, &EventsToProcess);

	if (RemovedCount > 0)
	{
		GES_LOG_DISPLAY(TEXT("Event[%s] - Removed %d listeners for receiver[%s]"), *EventId.GetName(), RemovedCount, *Receiver->GetName());
	}
	else
	{
		GES_LOG_WARNING(TEXT("Event[%s] - No listeners found for receiver[%s]"), *EventId.GetName(), *Receiver->GetName());
	}
}

void FGameEventManager::RemoveLambdaListener(const FEventId& EventId, const FString& LambdaListenerId)
{
	if (LambdaListenerId.IsEmpty())
	{
		GES_LOG_WARNING(TEXT("Event[%s] - Lambda listener ID cannot be empty"), *EventId.GetName());
		return;
	}

	FScopeLock Lock(&CriticalSection);

	FListenerContext* LambdaListener = LambdaListenerMap.Find(LambdaListenerId);
	if (!LambdaListener)
	{
		GES_LOG_WARNING(TEXT("Event[%s] - Lambda listener [%s] not found"), *EventId.GetName(), *LambdaListenerId);
		return;
	}

	FListenerContext ListenerToRemove = *LambdaListener;
	LambdaListenerMap.Remove(LambdaListenerId);

	RemoveListenerFromEvent(EventId, ListenerToRemove);

	GES_LOG_DISPLAY(TEXT("Event[%s] - Lambda listener [%s] removed successfully"), *EventId.GetName(), *LambdaListenerId);
}
#pragma endregion "Listener"

#pragma region "Send"

bool FGameEventManager::SendEvent(const FEventContext& EventContext)
{
	if (!EventContext.EventId.IsValid())
	{
		return false;
	}

	TArray<FListenerContext> ListenersSnapshot;
	TSharedPtr<FPinnedEventPayload> PinnedSnapshot;
	bool bHasSpecificTarget = false;
	FListenerContext SpecificTargetSnapshot;

	{
		FScopeLock Lock(&CriticalSection);

		FEventContext* TargetEvent = EventMap.Find(EventContext.EventId);
		if (!TargetEvent)
		{
			if (!EventContext.bPinned && (!EventContext.SpecificTarget || !EventContext.SpecificTarget->IsValid()))
			{
				GES_LOG_WARNING(TEXT("Event[%s] - No listeners registered"), *EventContext.EventId.GetName());
				return true;
			}

			CreateEventLocked(EventContext.EventId, EventContext.bPinned);
			TargetEvent = EventMap.Find(EventContext.EventId);
		}

		TargetEvent->bPinned = EventContext.bPinned;
		TargetEvent->PropertyContexts.Empty();

		if (EventContext.bPinned)
		{
			TargetEvent->PinnedPayload = FPinnedEventPayload::Create(EventContext.PropertyContexts);
			PinnedSnapshot = TargetEvent->PinnedPayload;
		}
		else
		{
			TargetEvent->PinnedPayload.Reset();
		}

		if (EventContext.SpecificTarget && EventContext.SpecificTarget->IsValid())
		{
			bHasSpecificTarget = true;
			SpecificTargetSnapshot = *EventContext.SpecificTarget;
		}

		// Snapshot valid listeners and prune stale/destroyed ones while locked
		ListenersSnapshot.Reserve(TargetEvent->Listeners.Num());
		for (int32 i = TargetEvent->Listeners.Num() - 1; i >= 0; --i)
		{
			if (!TargetEvent->Listeners[i].Receiver.IsValid())
			{
				const FListenerContext& Stale = TargetEvent->Listeners[i];
				if (Stale.LambdaFunction != nullptr && !Stale.FunctionName.IsEmpty())
				{
					LambdaListenerMap.Remove(Stale.FunctionName);
				}
				TargetEvent->Listeners.RemoveAt(i);
			}
		}

		ListenersSnapshot = TargetEvent->Listeners;

		if (TargetEvent->Listeners.Num() == 0)
		{
			if (TargetEvent->bPinned)
			{
				if (TargetEvent->HasValidParameters())
				{
					GES_LOG_DISPLAY(TEXT("Event[%s] - Pinned event saved with %d parameters, waiting for listener registration"),
					                *EventContext.EventId.GetName(), TargetEvent->GetParameterCount());
				}
				else
				{
					GES_LOG_DISPLAY(TEXT("Event[%s] - Pinned event saved (no parameters), waiting for listener registration"),
					                *EventContext.EventId.GetName());
				}
			}
			else
			{
				EventMap.Remove(EventContext.EventId);
			}

			if (!bHasSpecificTarget)
			{
				return true;
			}
		}
	}

	// Dispatch outside the critical section to prevent deadlocks and iterator invalidation on reentrant calls.
	const TArray<FPropertyContext>& DispatchParams = PinnedSnapshot.IsValid()
		? PinnedSnapshot->PropertyContexts
		: EventContext.PropertyContexts;

	if (bHasSpecificTarget)
	{
		if (SpecificTargetSnapshot.IsValid())
		{
			if (DispatchParams.Num() > 0)
			{
				SendPropertyEvent(&SpecificTargetSnapshot, EventContext.EventId, DispatchParams);
			}
			else
			{
				SendEventInternal(&SpecificTargetSnapshot);
			}
		}
		return true;
	}

	for (const FListenerContext& Listener : ListenersSnapshot)
	{
		if (!Listener.IsValid())
		{
			continue;
		}

		if (DispatchParams.Num() > 0)
		{
			SendPropertyEvent(&Listener, EventContext.EventId, DispatchParams);
		}
		else
		{
			SendEventInternal(&Listener);
			GES_LOG_DISPLAY(TEXT("Event[%s] -Triggered successfully -> %s"), *EventContext.EventId.GetName(), *Listener.ToString());
		}
	}

	return true;
}

bool FGameEventManager::SendEventInternal(const FEventId& EventId, UObject* WorldContext, const bool bPinned, const TArray<FPropertyContext>& PropertyContexts)
{
	if (!WorldContext || !EventId.IsValid())
	{
		return false;
	}

	FEventContext EventContext;
	EventContext.WorldContext = WorldContext;
	EventContext.EventId = EventId;
	EventContext.bPinned = bPinned;
	EventContext.SetPropertyContexts(PropertyContexts);

	return SendEvent(EventContext);
}

void FGameEventManager::SendEventInternal(const FListenerContext* Listener)
{
	if (!Listener || !Listener->IsValid())
	{
		return;
	}

	if (UFunction* Func = Listener->Function.Get())
	{
		if (!ValidateFunctionParameters(Func, TArray<FPropertyContext>()))
		{
			GES_LOG_WARNING(TEXT("Function[%s] has invalid parameters"), *Func->GetName());
			return;
		}
		if (UObject* ReceiverObj = Listener->Receiver.Get())
		{
			ReceiverObj->ProcessEvent(Func, nullptr);
		}
	}
	else if (Listener->LambdaFunction)
	{
		FPropertyContext EmptyProperty;
		Listener->LambdaFunction(EmptyProperty);
	}
	else if (Listener->PropertyDelegate.IsBound())
	{
		Listener->PropertyDelegate.Execute(TArray<FPropertyContext>());
	}
}

void FGameEventManager::SendPropertyEvent(const FListenerContext* Listener, const FEventId& EventId, const TArray<FPropertyContext>& PropertyContexts)
{
	if (!Listener || !Listener->IsValid())
	{
		return;
	}

	const FString EventKey = EventId.GetName();

	if (Listener->Function.IsValid())
	{
		SendFunctionEvent(Listener, PropertyContexts);
		GES_LOG_DISPLAY(TEXT("Event[%s] -Triggered successfully -> %s"), *EventKey, *Listener->ToString());
		return;
	}

	if (Listener->LambdaFunction)
	{
		FPropertyContext ParamProperty;

		if (PropertyContexts.Num() > 0)
		{
			ParamProperty.Property = nullptr;
			ParamProperty.PropertyPtr = const_cast<void*>(static_cast<const void*>(&PropertyContexts));
		}

		Listener->LambdaFunction(ParamProperty);
		GES_LOG_DISPLAY(TEXT("Event[%s] -Triggered successfully -> %s"), *EventKey, *Listener->ToString());
		return;
	}

	if (Listener->PropertyDelegate.IsBound())
	{
		Listener->PropertyDelegate.Execute(PropertyContexts);
		GES_LOG_DISPLAY(TEXT("Event[%s] -Triggered successfully -> %s"), *EventKey, *Listener->ToString());
	}
}

void FGameEventManager::SendFunctionEvent(const FListenerContext* Listener, const TArray<FPropertyContext>& PropertyContexts)
{
	UFunction* Func = Listener ? Listener->Function.Get() : nullptr;
	UObject* ReceiverObj = Listener ? Listener->Receiver.Get() : nullptr;
	if (!Func || !ReceiverObj)
	{
		return;
	}

	if (!ValidateFunctionParameters(Func, PropertyContexts))
	{
		return;
	}

	if (Func->ParmsSize == 0)
	{
		ReceiverObj->ProcessEvent(Func, nullptr);
		return;
	}

	uint8* ParamsBuffer = static_cast<uint8*>(FMemory::Malloc(Func->ParmsSize));
	FMemory::Memzero(ParamsBuffer, Func->ParmsSize);

	// Initialize all function parameters (including out/return parms) properly before use
	for (TFieldIterator<FProperty> PropIt(Func); PropIt && (PropIt->PropertyFlags & CPF_Parm); ++PropIt)
	{
		PropIt->InitializeValue_InContainer(ParamsBuffer);
	}

	TArray<FProperty*> Params;
	GetFunctionParameters(Func, Params);

	ProcessFunctionParameters(Params, PropertyContexts, ParamsBuffer, Func->GetName());

	ReceiverObj->ProcessEvent(Func, ParamsBuffer);

	for (TFieldIterator<FProperty> PropIt(Func); PropIt && (PropIt->PropertyFlags & CPF_Parm); ++PropIt)
	{
		PropIt->DestroyValue_InContainer(ParamsBuffer);
	}
	FMemory::Free(ParamsBuffer);
}

void FGameEventManager::ProcessFunctionParameters(const TArray<FProperty*>& Params, const TArray<FPropertyContext>& PropertyContexts, uint8* ParamsBuffer, const FString& FunctionName)
{
	if (Params.Num() == 0)
	{
		return;
	}

	for (int32 ParamIndex = 0; ParamIndex < Params.Num(); ++ParamIndex)
	{
		FProperty* DestProperty = Params[ParamIndex];

		if (ParamIndex < PropertyContexts.Num() && PropertyContexts[ParamIndex].IsValid())
		{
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
}

void FGameEventManager::CopyPropertyByType(const FProperty* DestProperty, const FPropertyContext& PropertyContext, uint8* ParamsBuffer)
{
	void* DestPtr = ParamsBuffer + DestProperty->GetOffset_ForUFunction();

	if (const FMapProperty* SrcMapProp = CastField<FMapProperty>(PropertyContext.Property.Get()))
	{
		if (const FMapProperty* DestMapProp = CastField<FMapProperty>(DestProperty))
		{
			CopyMapProperty(SrcMapProp, DestMapProp, PropertyContext.PropertyPtr, DestPtr);
		}
	}
	else if (const FSetProperty* SrcSetProp = CastField<FSetProperty>(PropertyContext.Property.Get()))
	{
		if (const FSetProperty* DestSetProp = CastField<FSetProperty>(DestProperty))
		{
			CopySetProperty(SrcSetProp, DestSetProp, PropertyContext.PropertyPtr, DestPtr);
		}
	}
	else if (const FArrayProperty* SrcArrayProp = CastField<FArrayProperty>(PropertyContext.Property.Get()))
	{
		if (const FArrayProperty* DestArrayProp = CastField<FArrayProperty>(DestProperty))
		{
			CopyArrayProperty(SrcArrayProp, DestArrayProp, PropertyContext.PropertyPtr, DestPtr);
		}
	}
	else
	{
		DestProperty->CopyCompleteValue(DestPtr, PropertyContext.PropertyPtr);
	}
}

void FGameEventManager::CopyMapProperty(const FMapProperty* SrcMapProp, const FMapProperty* DestMapProp, const void* SrcPtr, void* DestPtr)
{
	if (!SrcMapProp || !DestMapProp || !SrcPtr || !DestPtr)
	{
		return;
	}

	FScriptMapHelper SrcMapHelper(SrcMapProp, SrcPtr);
	FScriptMapHelper DestMapHelper(DestMapProp, DestPtr);
	DestMapHelper.EmptyValues();

	if (SrcMapHelper.Num() > 0)
	{
		for (int32 SparseIndex = 0; SparseIndex < SrcMapHelper.GetMaxIndex(); ++SparseIndex)
		{
			if (SrcMapHelper.IsValidIndex(SparseIndex))
			{
				const int32 NewIndex = DestMapHelper.AddUninitializedValue();

				uint8* SrcKey = SrcMapHelper.GetKeyPtr(SparseIndex);
				uint8* DestKey = DestMapHelper.GetKeyPtr(NewIndex);
				DestMapProp->KeyProp->InitializeValue(DestKey);
				DestMapProp->KeyProp->CopyCompleteValue(DestKey, SrcKey);

				uint8* SrcValue = SrcMapHelper.GetValuePtr(SparseIndex);
				uint8* DestValue = DestMapHelper.GetValuePtr(NewIndex);
				DestMapProp->ValueProp->InitializeValue(DestValue);
				DestMapProp->ValueProp->CopyCompleteValue(DestValue, SrcValue);
			}
		}

		DestMapHelper.Rehash();
	}
}

void FGameEventManager::CopySetProperty(const FSetProperty* SrcSetProp, const FSetProperty* DestSetProp, const void* SrcPtr, void* DestPtr)
{
	if (!SrcSetProp || !DestSetProp || !SrcPtr || !DestPtr)
	{
		return;
	}

	FScriptSetHelper SrcSetHelper(SrcSetProp, SrcPtr);
	FScriptSetHelper DestSetHelper(DestSetProp, DestPtr);
	DestSetHelper.EmptyElements();

	if (SrcSetHelper.Num() > 0)
	{
		for (int32 SparseIndex = 0; SparseIndex < SrcSetHelper.GetMaxIndex(); ++SparseIndex)
		{
			if (SrcSetHelper.IsValidIndex(SparseIndex))
			{
				uint8* SrcElement = SrcSetHelper.GetElementPtr(SparseIndex);

				const int32 NewIndex = DestSetHelper.AddUninitializedValue();
				uint8* DestElement = DestSetHelper.GetElementPtr(NewIndex);

				DestSetProp->ElementProp->InitializeValue(DestElement);
				DestSetProp->ElementProp->CopyCompleteValue(DestElement, SrcElement);
			}
		}

		DestSetHelper.Rehash();
	}
}

void FGameEventManager::CopyArrayProperty(const FArrayProperty* SrcArrayProp, const FArrayProperty* DestArrayProp, const void* SrcPtr, void* DestPtr)
{
	if (!SrcArrayProp || !DestArrayProp || !SrcPtr || !DestPtr)
	{
		return;
	}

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
	if (const FStructProperty* StructProp = CastField<FStructProperty>(PropertyContext.Property.Get()))
	{
		CopyStructProperty(DestProperty, StructProp, PropertyContext.PropertyPtr, ParamsBuffer);
	}
	else if (const FObjectProperty* ObjProp = CastField<FObjectProperty>(PropertyContext.Property.Get()))
	{
		CopyObjectProperty(DestProperty, ObjProp, PropertyContext.PropertyPtr, ParamsBuffer);
	}
	else if (const FByteProperty* ByteProp = CastField<FByteProperty>(PropertyContext.Property.Get()))
	{
		CopyByteToEnumProperty(DestProperty, ByteProp, PropertyContext.PropertyPtr, ParamsBuffer);
	}
	else if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(PropertyContext.Property.Get()))
	{
		CopyEnumToByteProperty(DestProperty, EnumProp, PropertyContext.PropertyPtr, ParamsBuffer);
	}
}

void FGameEventManager::CopyStructProperty(FProperty* DestProperty, const FStructProperty* StructProp, const void* SrcPtr, uint8* ParamsBuffer)
{
	if (const FStructProperty* DestStructProp = CastField<FStructProperty>(DestProperty))
	{
		if (DestStructProp->Struct == StructProp->Struct)
		{
			DestStructProp->CopyCompleteValue(ParamsBuffer + DestStructProp->GetOffset_ForUFunction(), SrcPtr);
		}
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
		void* DestPtr = ParamsBuffer + DestEnumProp->GetOffset_ForUFunction();
		const uint64 SourceValue = ByteProp->GetPropertyValue(SrcPtr);
		if (const FNumericProperty* UnderlyingProp = DestEnumProp->GetUnderlyingProperty())
		{
			UnderlyingProp->SetIntPropertyValue(DestPtr, SourceValue);
		}
	}
}

void FGameEventManager::CopyEnumToByteProperty(FProperty* DestProperty, const FEnumProperty* EnumProp, const void* SrcPtr, uint8* ParamsBuffer)
{
	if (const FByteProperty* DestByteProp = CastField<FByteProperty>(DestProperty))
	{
		void* DestPtr = ParamsBuffer + DestByteProp->GetOffset_ForUFunction();
		if (const FNumericProperty* UnderlyingProp = EnumProp->GetUnderlyingProperty())
		{
			const uint64 SourceValue = UnderlyingProp->GetUnsignedIntPropertyValue(SrcPtr);
			DestByteProp->SetPropertyValue(DestPtr, static_cast<uint8>(SourceValue));
		}
	}
}
#pragma endregion "Send"

#pragma region "Other Event"

bool FGameEventManager::HasEvent(const FEventId& EventId)
{
	FScopeLock Lock(&CriticalSection);
	return EventMap.Contains(EventId);
}

int32 FGameEventManager::GetEventListenerCount(const FEventId& EventId)
{
	FScopeLock Lock(&CriticalSection);

	if (const FEventContext* EventContext = EventMap.Find(EventId))
	{
		return EventContext->Listeners.Num();
	}
	return 0;
}

void FGameEventManager::UnpinEvent(const FEventId& EventId)
{
	FScopeLock Lock(&CriticalSection);

	if (FEventContext* TargetEvent = EventMap.Find(EventId))
	{
		if (TargetEvent->bPinned)
		{
			TargetEvent->bPinned = false;
			TargetEvent->PinnedPayload.Reset();

			for (FPropertyContext& Context : TargetEvent->PropertyContexts)
			{
				Context.Clean();
			}
			TargetEvent->PropertyContexts.Empty();

			GES_LOG_DISPLAY(TEXT("Event[%s] - Unpinned"), *EventId.GetName());

			if (TargetEvent->Listeners.Num() == 0)
			{
				EventMap.Remove(EventId);
			}
		}
		else
		{
			GES_LOG_WARNING(TEXT("Event[%s] - Event is already not pinned"), *EventId.GetName());
		}
	}
	else
	{
		GES_LOG_WARNING(TEXT("Event[%s] - Event does not exist, cannot unpin"), *EventId.GetName());
	}
}

int32 FGameEventManager::RemoveListenersForReceiverInternal(const UObject* Receiver, const TSet<FEventId>* EventsToProcess)
{
	if (!Receiver)
	{
		return 0;
	}

	const FObjectKey ReceiverKey(Receiver);
	int32 TotalRemovedCount = 0;
	int32 InvalidRemovedCount = 0;
	TSet<FEventId> EventsToCheck;

	if (EventsToProcess && EventsToProcess->Num() > 0)
	{
		for (const FEventId& EventId : *EventsToProcess)
		{
			if (FEventContext* TargetEvent = EventMap.Find(EventId))
			{
				for (int32 i = TargetEvent->Listeners.Num() - 1; i >= 0; --i)
				{
					const FListenerContext& CurrentListener = TargetEvent->Listeners[i];

					if (!CurrentListener.Receiver.IsValid())
					{
						if (CurrentListener.LambdaFunction != nullptr && !CurrentListener.FunctionName.IsEmpty())
						{
							LambdaListenerMap.Remove(CurrentListener.FunctionName);
						}
						TargetEvent->Listeners.RemoveAt(i);
						InvalidRemovedCount++;
						EventsToCheck.Add(EventId);
						continue;
					}

					if (CurrentListener.Receiver.Get() == Receiver)
					{
						if (CurrentListener.IsBoundToLambda() && !CurrentListener.FunctionName.IsEmpty())
						{
							LambdaListenerMap.Remove(CurrentListener.FunctionName);
						}

						TargetEvent->Listeners.RemoveAt(i);
						TotalRemovedCount++;
						EventsToCheck.Add(EventId);
					}
				}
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
			if (FEventContext* TargetEvent = EventMap.Find(Context.EventId))
			{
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
						TotalRemovedCount++;
						EventsToCheck.Add(Context.EventId);
						break;
					}
				}
			}
		}
	}

	if (EventsToProcess && EventsToProcess->Num() > 0)
	{
		if (TArray<FListener>* Contexts = ReceiverMap.Find(ReceiverKey))
		{
			for (int32 j = Contexts->Num() - 1; j >= 0; --j)
			{
				const FListener& Context = (*Contexts)[j];
				if (EventsToProcess->Contains(Context.EventId))
				{
					Contexts->RemoveAt(j);
				}
			}

			if (Contexts->Num() == 0)
			{
				ReceiverMap.Remove(ReceiverKey);
				GES_LOG_DISPLAY(TEXT("All listeners for receiver [%s] removed, cleaning from mapping table"), *Receiver->GetName());
			}
		}
	}
	else
	{
		ReceiverMap.Remove(ReceiverKey);
	}

	for (const FEventId& EventId : EventsToCheck)
	{
		if (FEventContext* TargetEvent = EventMap.Find(EventId))
		{
			if (TargetEvent->Listeners.Num() == 0 && !TargetEvent->bPinned)
			{
				EventMap.Remove(EventId);
				GES_LOG_DISPLAY(TEXT("Event[%s] - No listeners remaining after receiver cleanup, event deleted"), *EventId.GetName());
			}
		}
	}

	if (InvalidRemovedCount > 0)
	{
		GES_LOG_DISPLAY(TEXT("Cleaned %d invalid listeners during receiver cleanup"), InvalidRemovedCount);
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

	const int32 RemovedCount = RemoveListenersForReceiverInternal(Receiver, nullptr);

	if (RemovedCount > 0)
	{
		GES_LOG_DISPLAY(TEXT("RemoveAllListenersForReceiver - Removed %d listeners for receiver[%s]"), RemovedCount, *Receiver->GetName());
	}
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

	GES_LOG_DISPLAY(TEXT("Event[%s] - CreateEvent : %s"), *EventId.GetName(), bPinned ? TEXT("Pinned") : TEXT("Unpinned"));
}

void FGameEventManager::DeleteEventLocked(const FEventId& EventId)
{
	if (EventMap.Contains(EventId))
	{
		EventMap.Remove(EventId);
		GES_LOG_DISPLAY(TEXT("Event[%s] - DeletedEvent"), *EventId.GetName());
	}
}

#pragma endregion
