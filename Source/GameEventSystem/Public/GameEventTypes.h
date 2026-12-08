#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/FieldPath.h"
#include "UObject/ObjectKey.h"
#include "GameEventTypes.generated.h"

class FReferenceCollector;

/** 单个事件参数的反射属性描述符与数据指针 */
USTRUCT(BlueprintType)
struct GAMEEVENTSYSTEM_API FPropertyContext
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "GameEventSystem|Property")
	TFieldPath<FProperty> Property;
	void* PropertyPtr;

	FPropertyContext() : Property(nullptr), PropertyPtr(nullptr)
	{
	}

	FPropertyContext(FProperty* InProperty, void* InPropertyPtr)
		: Property(InProperty), PropertyPtr(InPropertyPtr)
	{
	}

	/** 检查属性描述符与数据地址是否均有效 */
	bool IsValid() const
	{
		return Property.Get() != nullptr && PropertyPtr != nullptr;
	}

	/** 清空属性与数据引用 */
	void Clean()
	{
		Property = nullptr;
		PropertyPtr = nullptr;
	}
};

DECLARE_DYNAMIC_DELEGATE_OneParam(FEventPropertyDelegate, const TArray<FPropertyContext>&, Property);

/** 粘性事件单个参数的堆上深拷贝存储 */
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

	/** 从参数上下文深拷贝值到堆内存 */
	bool InitializeFrom(const FPropertyContext& Source);
	/** 析构并释放持有的堆内存与反射引用 */
	void Reset();
	/** 返回当前存储是否有效 */
	bool IsValid() const { return Property.Get() != nullptr && Data != nullptr; }
	/** 构造指向当前深拷贝数据的参数上下文视图 */
	FPropertyContext ToPropertyContext() const { return FPropertyContext(Property.Get(), Data); }
	/** 向 GC 上报内部持有的 UObject 引用 */
	void AddReferencedObjects(FReferenceCollector& Collector);
};

/** 粘性事件的不可变共享参数载荷，通过 TSharedPtr 快照支持锁外安全派发 */
struct GAMEEVENTSYSTEM_API FPinnedEventPayload
{
	FPinnedEventPayload() = default;
	FPinnedEventPayload(const FPinnedEventPayload&) = delete;
	FPinnedEventPayload& operator=(const FPinnedEventPayload&) = delete;
	FPinnedEventPayload(FPinnedEventPayload&&) = default;
	FPinnedEventPayload& operator=(FPinnedEventPayload&&) = default;

	TArray<FPinnedPropertyValue> StoredValues;
	TArray<FPropertyContext> PropertyContexts;

	/** 从参数上下文列表构建深拷贝载荷；参数为空时返回空指针 */
	static TSharedPtr<FPinnedEventPayload> Create(const TArray<FPropertyContext>& SourceContexts);

	bool HasValidParameters() const { return PropertyContexts.Num() > 0; }
	int32 GetParameterCount() const { return PropertyContexts.Num(); }
	void AddReferencedObjects(FReferenceCollector& Collector);
};

/** 事件唯一标识，支持字符串与 GameplayTag 两种来源 */
USTRUCT(BlueprintType)
struct GAMEEVENTSYSTEM_API FEventId
{
	GENERATED_BODY()

	UPROPERTY()
	FGameplayTag Tag;

	/** 字符串形式事件名，如 "A.B.C" */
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

	const FString& GetName() const { return Key; }
	const FString& ToString() const { return Key; }
	bool IsValid() const { return !Key.IsEmpty(); }

	bool operator==(const FEventId& Other) const { return Key == Other.Key; }
	bool operator!=(const FEventId& Other) const { return Key != Other.Key; }

	friend uint32 GetTypeHash(const FEventId& EventId)
	{
		return GetTypeHash(EventId.Key);
	}

	/** 将 GameplayTag 规范化为事件名字符串 */
	static FString TagToEventName(const FGameplayTag InTag)
	{
		if (!InTag.IsValid())
		{
			return FString();
		}

		FString TagString = InTag.ToString();
		static const FString Prefix = TEXT("GameplayTag.");
		if (TagString.StartsWith(Prefix))
		{
			return TagString.RightChop(Prefix.Len());
		}
		return TagString;
	}
};

/** 监听器绑定类型 */
enum class EGameEventListenerKind : uint8
{
	Function,
	Lambda,
	Delegate
};

/** 单个事件监听器的绑定上下文（支持 UFunction、C++ Lambda 与蓝图动态委托） */
struct GAMEEVENTSYSTEM_API FListenerContext
{
	TWeakObjectPtr<> Receiver;
	/** 注册时缓存的接收者键，供 Receiver 被 GC 后清理 ReceiverMap 僵尸条目 */
	FObjectKey ReceiverKey;
	FString FunctionName;
	TWeakObjectPtr<UFunction> Function;
	FEventPropertyDelegate PropertyDelegate;
	/** 强类型参数列表回调（共享指针避免 SendEvent 快照拷贝时堆克隆 TFunction） */
	TSharedPtr<TFunction<void(const TArray<FPropertyContext>&)>> LambdaFunction;

	FListenerContext() : Receiver(nullptr), Function(nullptr)
	{
	}

	/** 检查接收者与绑定回调是否有效 */
	bool IsValid() const
	{
		return Receiver.IsValid() && (PropertyDelegate.IsBound() || LambdaFunction.IsValid() || Function.IsValid());
	}

	/** 按 FunctionName 在 Receiver 上解析对应的 UFunction */
	bool LinkFunction()
	{
		if (!Receiver.IsValid() || FunctionName.IsEmpty())
		{
			return false;
		}
		Function = Receiver->FindFunction(FName(*FunctionName));
		return Function.IsValid();
	}

	bool IsBoundToDelegate() const { return Receiver.IsValid() && PropertyDelegate.IsBound(); }
	bool IsBoundToLambda() const { return Receiver.IsValid() && LambdaFunction.IsValid(); }

	/** 返回当前监听器的绑定类型 */
	EGameEventListenerKind GetListenerKind() const
	{
		if (LambdaFunction.IsValid())
		{
			return EGameEventListenerKind::Lambda;
		}
		if (PropertyDelegate.IsBound())
		{
			return EGameEventListenerKind::Delegate;
		}
		return EGameEventListenerKind::Function;
	}

	/** 返回用于去重与哈希的规范标识符 */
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
		if (const UFunction* FuncPtr = Function.Get())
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

		const EGameEventListenerKind KindA = GetListenerKind();
		const EGameEventListenerKind KindB = Other.GetListenerKind();
		if (KindA != KindB)
		{
			// 允许按 FunctionName 移除已注册的 Lambda 监听器
			return !FunctionName.IsEmpty() && !Other.FunctionName.IsEmpty() && FunctionName == Other.FunctionName;
		}

		const FString IdA = GetCanonicalIdentifier();
		const FString IdB = Other.GetCanonicalIdentifier();
		if (!IdA.IsEmpty() && !IdB.IsEmpty())
		{
			return IdA == IdB;
		}

		if (KindA == EGameEventListenerKind::Lambda)
		{
			return LambdaFunction.Get() == Other.LambdaFunction.Get();
		}
		if (KindA == EGameEventListenerKind::Function && Function.IsValid() && Other.Function.IsValid())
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

/** ReceiverMap 中记录的监听条目 */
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

/** 事件上下文基础信息 */
struct GAMEEVENTSYSTEM_API FEventContextBase
{
	FEventId EventId;
	UObject* WorldContext;
	bool bPinned;

	FEventContextBase() : WorldContext(nullptr), bPinned(false)
	{
	}

	FEventContextBase(const FString& InEventName, UObject* InWorldContext, const bool InPinned)
		: EventId(InEventName), WorldContext(InWorldContext), bPinned(InPinned)
	{
	}
};

/** 事件派发与表内存储上下文 */
struct GAMEEVENTSYSTEM_API FEventContext : FEventContextBase
{
	TArray<FListenerContext> Listeners;

	/** 同步 SendEvent 期间的临时参数引用列表 */
	TArray<FPropertyContext> PropertyContexts;

	/** 粘性事件的堆上深拷贝参数载荷 */
	TSharedPtr<FPinnedEventPayload> PinnedPayload;

	/** 粘性事件所属关卡 World（由 GameInstance 级对象发送时为空，切关仅清理归属旧 World 的粘性事件） */
	TWeakObjectPtr<class UWorld> PinnedWorld;

	FListenerContext* SpecificTarget;

	FEventContext() : SpecificTarget(nullptr)
	{
	}

	FEventContext(const FEventContextBase& Context)
		: FEventContextBase(Context), SpecificTarget(nullptr)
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
};
