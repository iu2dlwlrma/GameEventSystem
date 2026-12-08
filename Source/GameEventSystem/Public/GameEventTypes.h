#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/FieldPath.h"
#include "UObject/ObjectKey.h"
#include "GameEventTypes.generated.h"

class FReferenceCollector;

USTRUCT(BlueprintType)
struct GAMEEVENTSYSTEM_API FPropertyContext
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "GameEventSystem|Property")
	TFieldPath<FProperty> Property;
	void* PropertyPtr;

	FPropertyContext() : Property(nullptr),
	                     PropertyPtr(nullptr)
	{
	}

	FPropertyContext(FProperty* InProperty, void* InPropertyPtr) : Property(InProperty),
	                                                               PropertyPtr(InPropertyPtr)
	{
	}

	bool IsValid() const
	{
		return Property.Get() != nullptr && PropertyPtr != nullptr;
	}

	void Clean()
	{
		Property = nullptr;
		PropertyPtr = nullptr;
	}
};

DECLARE_DYNAMIC_DELEGATE_OneParam(FEventPropertyDelegate, const TArray<FPropertyContext>&, Property);

/**
 * Owns a heap-allocated deep copy of a single reflected property value for pinned events.
 */
struct GAMEEVENTSYSTEM_API FPinnedPropertyValue
{
	TFieldPath<FProperty> Property;
	TObjectPtr<UObject> PropertyOwner = nullptr;
	void* Data = nullptr;

	FPinnedPropertyValue() = default;
	~FPinnedPropertyValue();

	FPinnedPropertyValue(const FPinnedPropertyValue&) = delete;
	FPinnedPropertyValue& operator=(const FPinnedPropertyValue&) = delete;

	FPinnedPropertyValue(FPinnedPropertyValue&& Other) noexcept;
	FPinnedPropertyValue& operator=(FPinnedPropertyValue&& Other) noexcept;

	bool InitializeFrom(const FPropertyContext& Source);
	void Reset();
	bool IsValid() const { return Property.Get() != nullptr && Data != nullptr; }
	FPropertyContext ToPropertyContext() const { return FPropertyContext(Property.Get(), Data); }
	void AddReferencedObjects(FReferenceCollector& Collector);
};

/**
 * Shared, immutable-after-creation heap storage for all parameters of a pinned event.
 * Holding a TSharedPtr snapshot allows safe lock-free dispatch even if UnpinEvent is called mid-callback.
 */
struct GAMEEVENTSYSTEM_API FPinnedEventPayload
{
	FPinnedEventPayload() = default;
	FPinnedEventPayload(const FPinnedEventPayload&) = delete;
	FPinnedEventPayload& operator=(const FPinnedEventPayload&) = delete;
	FPinnedEventPayload(FPinnedEventPayload&&) = default;
	FPinnedEventPayload& operator=(FPinnedEventPayload&&) = default;

	TArray<FPinnedPropertyValue> StoredValues;
	TArray<FPropertyContext> PropertyContexts;

	static TSharedPtr<FPinnedEventPayload> Create(const TArray<FPropertyContext>& SourceContexts);

	bool HasValidParameters() const { return PropertyContexts.Num() > 0; }
	int32 GetParameterCount() const { return PropertyContexts.Num(); }
	void AddReferencedObjects(FReferenceCollector& Collector);
};

USTRUCT(BlueprintType)
struct GAMEEVENTSYSTEM_API FEventId
{
	GENERATED_BODY()

	UPROPERTY()
	FGameplayTag Tag;

	/** String format event identifier, format: "A.B.C" */
	UPROPERTY(BlueprintReadWrite, Category = "GameEventSystem")
	FString Key;

	FEventId() = default;

	explicit FEventId(const FString& InStringId) : Key(InStringId)
	{
	}

	explicit FEventId(const FGameplayTag& InTag) : Tag(InTag)
	{
		Key = TagToEventName(InTag);
	}

	const FString& GetName() const
	{
		return Key;
	}

	const FString& ToString() const
	{
		return Key;
	}

	bool IsValid() const
	{
		return !Key.IsEmpty();
	}

	bool operator==(const FEventId& Other) const
	{
		return Key == Other.Key;
	}

	bool operator!=(const FEventId& Other) const
	{
		return Key != Other.Key;
	}

	friend uint32 GetTypeHash(const FEventId& EventId)
	{
		return GetTypeHash(EventId.Key);
	}

	/** Convert GameplayTag to event name */
	static FString TagToEventName(const FGameplayTag InTag)
	{
		if (!InTag.IsValid())
		{
			return FString();
		}

		FString TagString = InTag.ToString();
		const FString Prefix = TEXT("GameplayTag.");

		if (TagString.StartsWith(Prefix))
		{
			return TagString.RightChop(Prefix.Len());
		}
		return TagString;
	}
};

struct GAMEEVENTSYSTEM_API FListenerContext
{
	TWeakObjectPtr<> Receiver;
	/** 注册时缓存的接收者对象键，供 Receiver 被 GC 销毁后同步清理 ReceiverMap 僵尸条目 */
	FObjectKey ReceiverKey;
	FString FunctionName;
	TWeakObjectPtr<UFunction> Function;
	FEventPropertyDelegate PropertyDelegate;
	/** 强类型参数列表回调（共享指针封装，避免 SendEvent 快照拷贝时堆克隆 TFunction） */
	TSharedPtr<TFunction<void(const TArray<FPropertyContext>&)>> LambdaFunction;

	FListenerContext() : Receiver(nullptr),
	                     Function(nullptr)
	{
	}

	bool IsValid() const
	{
		if (!Receiver.IsValid())
		{
			return false;
		}

		if (PropertyDelegate.IsBound())
		{
			return true;
		}

		if (LambdaFunction.IsValid())
		{
			return true;
		}

		return Function.IsValid();
	}

	bool LinkFunction()
	{
		if (!Receiver.IsValid() || FunctionName.IsEmpty())
		{
			return false;
		}

		Function = Receiver->FindFunction(FName(*FunctionName));
		return Function.IsValid();
	}

	bool IsBoundToDelegate() const
	{
		if (!Receiver.IsValid())
		{
			return false;
		}
		return PropertyDelegate.IsBound();
	}

	bool IsBoundToLambda() const
	{
		if (!Receiver.IsValid())
		{
			return false;
		}
		return LambdaFunction.IsValid();
	}

	uint8 GetListenerKind() const
	{
		if (LambdaFunction.IsValid())
		{
			return 1;
		}
		if (PropertyDelegate.IsBound())
		{
			return 2;
		}
		return 0;
	}

	FString GetCanonicalIdentifier() const
	{
		if (!FunctionName.IsEmpty())
		{
			return FunctionName;
		}
		if (PropertyDelegate.IsBound())
		{
			return PropertyDelegate.GetFunctionName().ToString();
		}
		if (UFunction* FuncPtr = Function.Get())
		{
			return FuncPtr->GetName();
		}
		return FString();
	}

	bool operator==(const FListenerContext& Other) const
	{
		if (Receiver != Other.Receiver)
		{
			return false;
		}

		const uint8 KindA = GetListenerKind();
		const uint8 KindB = Other.GetListenerKind();
		if (KindA != KindB)
		{
			// Allow matching a FunctionName-only removal query against a Lambda listener by unique FunctionName
			if (!FunctionName.IsEmpty() && !Other.FunctionName.IsEmpty())
			{
				return FunctionName == Other.FunctionName;
			}
			return false;
		}

		const FString IdA = GetCanonicalIdentifier();
		const FString IdB = Other.GetCanonicalIdentifier();
		if (!IdA.IsEmpty() && !IdB.IsEmpty())
		{
			return IdA == IdB;
		}

		if (KindA == 1)
		{
			return LambdaFunction.Get() == Other.LambdaFunction.Get();
		}

		if (KindA == 0 && Function.IsValid() && Other.Function.IsValid())
		{
			return Function.Get() == Other.Function.Get();
		}

		return false;
	}

	FString ToString() const
	{
		if (!Receiver.IsValid())
		{
			return TEXT("Invalid Receiver");
		}
		return FString::Printf(TEXT("%s::%s"), *Receiver->GetName(), *GetName());
	}

	FString GetName() const
	{
		const FString Id = GetCanonicalIdentifier();
		return !Id.IsEmpty() ? Id : TEXT("Lambda");
	}

	friend uint32 GetTypeHash(const FListenerContext& Listener)
	{
		uint32 Hash = GetTypeHash(Listener.Receiver);
		const FString CanonicalId = Listener.GetCanonicalIdentifier();
		if (!CanonicalId.IsEmpty())
		{
			Hash = HashCombine(Hash, GetTypeHash(CanonicalId));
		}
		else if (Listener.LambdaFunction.IsValid())
		{
			Hash = HashCombine(Hash, PointerHash(Listener.LambdaFunction.Get()));
		}
		return Hash;
	}
};

struct GAMEEVENTSYSTEM_API FListener
{
	FEventId EventId;
	FListenerContext Listener;

	FListener() = default;

	bool operator==(const FListener& Other) const
	{
		return EventId == Other.EventId && Listener == Other.Listener;
	}
};

struct GAMEEVENTSYSTEM_API FEventContextBase
{
	FEventId EventId;
	UObject* WorldContext;
	bool bPinned;

	FEventContextBase() : WorldContext(nullptr),
	                      bPinned(false)
	{
	}

	FEventContextBase(const FString& InEventName, UObject* InWorldContext, const bool InPinned) : EventId(InEventName),
	                                                                                              WorldContext(InWorldContext),
	                                                                                              bPinned(InPinned)
	{
	}
};

struct GAMEEVENTSYSTEM_API FEventContext : FEventContextBase
{
	TArray<FListenerContext> Listeners;

	/** Transient parameter references used during synchronous SendEvent dispatch. */
	TArray<FPropertyContext> PropertyContexts;

	/** Owned deep-copied parameter storage for pinned events (safe across stack unwind and GC). */
	TSharedPtr<FPinnedEventPayload> PinnedPayload;

	/** 粘性事件所属的关卡 World（若由 GameInstance 级对象发送则为空，切关时仅清理归属旧 World 的粘性事件） */
	TWeakObjectPtr<class UWorld> PinnedWorld;

	FListenerContext* SpecificTarget;

	FEventContext() : SpecificTarget(nullptr)
	{
	}

	FEventContext(const FEventContextBase& Context) : FEventContextBase(Context),
	                                                  SpecificTarget(nullptr)
	{
	}

	void AddPropertyContext(const FPropertyContext& Context)
	{
		PropertyContexts.Add(Context);
	}

	void AddPropertyContext(FProperty* Property, void* PropertyPtr, FListenerContext* InSpecificTarget = nullptr)
	{
		SpecificTarget = InSpecificTarget;
		PropertyContexts.Add(FPropertyContext(Property, PropertyPtr));
	}

	void SetPropertyContexts(const TArray<FPropertyContext>& Contexts)
	{
		PropertyContexts = Contexts;
	}

	int32 GetParameterCount() const
	{
		if (PinnedPayload.IsValid())
		{
			return PinnedPayload->GetParameterCount();
		}
		return PropertyContexts.Num();
	}

	bool HasValidParameters() const
	{
		if (PinnedPayload.IsValid())
		{
			return PinnedPayload->HasValidParameters();
		}
		return PropertyContexts.Num() > 0;
	}
};
