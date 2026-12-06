#pragma once

#include "CoreMinimal.h"
#include "EdGraph/EdGraphPin.h"
#include "GameEventTypes.h"
#include "UObject/SoftObjectPath.h"
#include "GameEventNodeTypes.generated.h"

static inline struct FGlobalConfig
{
	int32 MaxParameterNum = 8;
} GlobalConfig;

UENUM(BlueprintType)
enum class EEventIdType : uint8
{
	TagBased UMETA(DisplayName = "Tag"),
	StringBased UMETA(DisplayName = "String"),
};

UENUM(BlueprintType)
enum class EEventBindType : uint8
{
	FunctionName UMETA(DisplayName = "FunctionName"),
	Delegate UMETA(DisplayName = "Delegate")
};

USTRUCT(BlueprintType)
struct GAMEEVENTNODE_API FEventParameterInfo
{
	GENERATED_BODY()

	UPROPERTY()
	FName PinCategory;

	UPROPERTY()
	FName PinSubCategory;

	UPROPERTY()
	TWeakObjectPtr<UObject> PinSubCategoryObject;

	/** Persisted soft path so unloaded Blueprint Structs/Enums/Classes can be resolved on demand. */
	UPROPERTY()
	FSoftObjectPath PinSubCategoryObjectPath;

	UPROPERTY()
	FEdGraphTerminalType PinValueType;

	/** Persisted soft path for Map value sub-category object. */
	UPROPERTY()
	FSoftObjectPath ValueSubCategoryObjectPath;

	UPROPERTY()
	EPinContainerType ContainerType;

	FEventParameterInfo() : ContainerType(EPinContainerType::None)
	{
	}

	FEventParameterInfo(
		const FName& InPinCategory,
		const FName& InPinSubCategory,
		const TWeakObjectPtr<UObject>& InPinSubCategoryObject,
		const FEdGraphTerminalType& InPinValueType,
		const EPinContainerType InContainerType)
		: PinCategory(InPinCategory)
		, PinSubCategory(InPinSubCategory)
		, PinSubCategoryObject(InPinSubCategoryObject)
		, PinSubCategoryObjectPath(InPinSubCategoryObject.IsValid() ? FSoftObjectPath(InPinSubCategoryObject.Get()) : FSoftObjectPath())
		, PinValueType(InPinValueType)
		, ValueSubCategoryObjectPath(InPinValueType.TerminalSubCategoryObject.IsValid() ? FSoftObjectPath(InPinValueType.TerminalSubCategoryObject.Get()) : FSoftObjectPath())
		, ContainerType(InContainerType)
	{
	}

	FEventParameterInfo(const FEdGraphPinType& InPinType)
		: PinCategory(InPinType.PinCategory)
		, PinSubCategory(InPinType.PinSubCategory)
		, PinSubCategoryObject(InPinType.PinSubCategoryObject)
		, PinSubCategoryObjectPath(InPinType.PinSubCategoryObject.IsValid() ? FSoftObjectPath(InPinType.PinSubCategoryObject.Get()) : FSoftObjectPath())
		, PinValueType(InPinType.PinValueType)
		, ValueSubCategoryObjectPath(InPinType.PinValueType.TerminalSubCategoryObject.IsValid() ? FSoftObjectPath(InPinType.PinValueType.TerminalSubCategoryObject.Get()) : FSoftObjectPath())
		, ContainerType(InPinType.ContainerType)
	{
	}

	/** Lazily resolve/load soft object references on the game thread when a node actually needs the type. */
	void ResolveObjects()
	{
		if (!PinSubCategoryObject.IsValid() && PinSubCategoryObjectPath.IsValid())
		{
			UObject* Resolved = PinSubCategoryObjectPath.ResolveObject();
			if (!Resolved && IsInGameThread())
			{
				Resolved = PinSubCategoryObjectPath.TryLoad();
			}
			PinSubCategoryObject = Resolved;
		}

		if (IsMap() && !PinValueType.TerminalSubCategoryObject.IsValid() && ValueSubCategoryObjectPath.IsValid())
		{
			UObject* ResolvedValue = ValueSubCategoryObjectPath.ResolveObject();
			if (!ResolvedValue && IsInGameThread())
			{
				ResolvedValue = ValueSubCategoryObjectPath.TryLoad();
			}
			PinValueType.TerminalSubCategoryObject = ResolvedValue;
		}
	}

	FSoftObjectPath GetEffectiveSubCategoryObjectPath() const
	{
		if (PinSubCategoryObject.IsValid())
		{
			return FSoftObjectPath(PinSubCategoryObject.Get());
		}
		return PinSubCategoryObjectPath;
	}

	FSoftObjectPath GetEffectiveValueSubCategoryObjectPath() const
	{
		if (PinValueType.TerminalSubCategoryObject.IsValid())
		{
			return FSoftObjectPath(PinValueType.TerminalSubCategoryObject.Get());
		}
		return ValueSubCategoryObjectPath;
	}

	bool operator==(const FEventParameterInfo& Other) const
	{
		if (PinCategory != Other.PinCategory ||
		    PinSubCategory != Other.PinSubCategory ||
		    ContainerType != Other.ContainerType ||
		    GetEffectiveSubCategoryObjectPath() != Other.GetEffectiveSubCategoryObjectPath())
		{
			return false;
		}

		if (IsMap())
		{
			if (PinValueType.TerminalCategory != Other.PinValueType.TerminalCategory ||
			    PinValueType.TerminalSubCategory != Other.PinValueType.TerminalSubCategory ||
			    GetEffectiveValueSubCategoryObjectPath() != Other.GetEffectiveValueSubCategoryObjectPath())
			{
				return false;
			}
		}

		return true;
	}

	bool operator!=(const FEventParameterInfo& Other) const
	{
		return !(*this == Other);
	}

	FString ToString() const
	{
		FString Result = PinCategory.ToString() + TEXT(".") + PinSubCategory.ToString();
		if (PinSubCategoryObject.IsValid())
		{
			Result += TEXT(".") + PinSubCategoryObject->GetName();
		}
		else if (PinSubCategoryObjectPath.IsValid())
		{
			Result += TEXT(".") + PinSubCategoryObjectPath.GetAssetName();
		}
		if (IsArray())
		{
			Result += TEXT(" Array");
		}
		if (IsSet())
		{
			Result += TEXT(" Set");
		}
		if (IsMap())
		{
			Result += TEXT(".") + PinValueType.TerminalCategory.ToString() + TEXT(" Map");
		}
		return Result;
	}

	FORCEINLINE bool IsContainer() const
	{
		return ContainerType != EPinContainerType::None;
	}

	FORCEINLINE bool IsArray() const
	{
		return ContainerType == EPinContainerType::Array;
	}

	FORCEINLINE bool IsSet() const
	{
		return ContainerType == EPinContainerType::Set;
	}

	FORCEINLINE bool IsMap() const
	{
		return ContainerType == EPinContainerType::Map;
	}

	FORCEINLINE bool IsValid() const
	{
		return !PinCategory.IsNone();
	}
};

USTRUCT(BlueprintType)
struct GAMEEVENTNODE_API FEventTypeInfo
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FEventParameterInfo> Parameters;

	FEventTypeInfo() = default;

	FEventTypeInfo(
		const FName& InPinCategory,
		const FName& InPinSubCategory,
		const TWeakObjectPtr<UObject>& InPinSubCategoryObject,
		const FEdGraphTerminalType& InPinValueType,
		const EPinContainerType InContainerType)
	{
		Parameters.Add(FEventParameterInfo(InPinCategory, InPinSubCategory, InPinSubCategoryObject, InPinValueType, InContainerType));
	}

	FEventTypeInfo(const TArray<FEventParameterInfo>& InParameters) : Parameters(InParameters)
	{
	}

	FORCEINLINE void Add(
		const FName& InPinCategory,
		const FName& InPinSubCategory,
		const TWeakObjectPtr<UObject>& InPinSubCategoryObject,
		const FEdGraphTerminalType& InPinValueType,
		const EPinContainerType InContainerType)
	{
		Parameters.Add(FEventParameterInfo(InPinCategory, InPinSubCategory, InPinSubCategoryObject, InPinValueType, InContainerType));
	}

	void ResolveObjects()
	{
		for (FEventParameterInfo& Param : Parameters)
		{
			Param.ResolveObjects();
		}
	}

	bool operator==(const FEventTypeInfo& Other) const
	{
		return Parameters == Other.Parameters;
	}

	bool operator!=(const FEventTypeInfo& Other) const
	{
		return !(*this == Other);
	}

	FString ToString() const
	{
		if (Parameters.Num() > 0)
		{
			FString Result = FString::Printf(TEXT("MultiParam(%d): "), Parameters.Num());
			for (int32 i = 0; i < Parameters.Num(); ++i)
			{
				if (i > 0)
				{
					Result += TEXT(", ");
				}
				Result += Parameters[i].ToString();
			}
			return Result;
		}
		return FString(TEXT("NoParams"));
	}

	FORCEINLINE bool IsValid() const
	{
		return Parameters.Num() > 0;
	}

	FORCEINLINE bool HasParameters() const
	{
		return Parameters.Num() > 0;
	}

	FORCEINLINE bool IsMultiParameter() const
	{
		return Parameters.Num() > 1;
	}

	FORCEINLINE int32 GetParameterCount() const
	{
		return FMath::Max(Parameters.Num(), 0);
	}

	const FEventParameterInfo* GetParameterInfo(const int32 Index) const
	{
		if (Parameters.IsValidIndex(Index))
		{
			return &Parameters[Index];
		}
		return nullptr;
	}
};

struct GAMEEVENTNODE_API FEventTypeRegistry
{
	TMap<FString, FEventTypeInfo> EventTypes;

	void RegisterEventType(const FString& EventName, const FEventTypeInfo& TypeInfo)
	{
		EventTypes.Add(EventName, TypeInfo);
	}

	const FEventTypeInfo* GetEventTypeInfo(const FString& EventName) const
	{
		return EventTypes.Find(EventName);
	}

	bool IsEventRegistered(const FString& EventName) const
	{
		return EventTypes.Contains(EventName);
	}

	void UnregisterEventType(const FString& EventName)
	{
		EventTypes.Remove(EventName);
	}

	void ClearAll()
	{
		EventTypes.Empty();
	}
};
