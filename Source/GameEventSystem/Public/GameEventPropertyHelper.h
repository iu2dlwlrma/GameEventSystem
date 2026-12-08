#pragma once

#include "CoreMinimal.h"
#include "UObject/UnrealType.h"
#include "UObject/PropertyPortFlags.h"
#include "UObject/Class.h"
#include "Engine/Engine.h"
#include "Templates/UnrealTypeTraits.h"
#include "Math/Vector.h"
#include "Serialization/MemoryWriter.h"
#include "GameEventTypes.h"
#include <atomic>
#include <type_traits>
#include <utility>
#include <functional>
#include "Logger.h"

/**
 * Thread-safe owner and cache for synthetic FProperty descriptors created from C++ types.
 * Eliminates per-SendEvent FProperty heap allocations and leaks; released cleanly on module shutdown.
 */
class GAMEEVENTSYSTEM_API FGameEventPropertyCache
{
public:
	static FGameEventPropertyCache& Get();
	static FFieldVariant GetPropertyOwner();

	FProperty* GetOrCreateProperty(std::atomic<FProperty*>& CacheSlot, TFunctionRef<FProperty*()> Creator);
	void Clear();

private:
	FGameEventPropertyCache() = default;
	~FGameEventPropertyCache();

	FCriticalSection CacheCriticalSection;
	TArray<FProperty*> OwnedProperties;
	TArray<std::atomic<FProperty*>*> RegisteredSlots;
};

#pragma region "Lambda type derivation tool"

template<typename Lambda>
struct TLambdaTraits;

// Specialization for plain function pointers
template<typename R, typename... Args>
struct TLambdaTraits<R(*)(Args...)>
{
	using ReturnType = R;
	using ArgsTuple = std::tuple<Args...>;
	static constexpr size_t ArgsCount = sizeof...(Args);

	template<size_t Index>
	using ArgType = std::tuple_element_t<Index, ArgsTuple>;
};

// Specialization for member function pointers
template<typename R, typename C, typename... Args>
struct TLambdaTraits<R(C::*)(Args...)>
{
	using ReturnType = R;
	using ArgsTuple = std::tuple<Args...>;
	static constexpr size_t ArgsCount = sizeof...(Args);

	template<size_t Index>
	using ArgType = std::tuple_element_t<Index, ArgsTuple>;
};

// Specialization for const member function pointers
template<typename R, typename C, typename... Args>
struct TLambdaTraits<R(C::*)(Args...) const>
{
	using ReturnType = R;
	using ArgsTuple = std::tuple<Args...>;
	static constexpr size_t ArgsCount = sizeof...(Args);

	template<size_t Index>
	using ArgType = std::tuple_element_t<Index, ArgsTuple>;
};

// Universal specialization for Lambda expressions and function objects
template<typename Lambda>
struct TLambdaTraits : TLambdaTraits<decltype(&Lambda::operator())>
{
};

// Auxiliary template alias
template<typename Lambda>
using TLambdaArgsTuple = typename TLambdaTraits<Lambda>::ArgsTuple;

template<typename Lambda>
constexpr size_t TLambdaArgsCount = TLambdaTraits<Lambda>::ArgsCount;

template<typename Lambda, size_t Index>
using TLambdaArgType = typename TLambdaTraits<Lambda>::template ArgType<Index>;

#pragma endregion

#pragma region "TypeTraits"
template<typename T, typename = void>
struct THasStaticClass : std::false_type
{
};

template<typename T>
struct THasStaticClass<T, std::void_t<decltype(T::StaticClass())>> : std::true_type
{
};

template<typename T, typename = void>
struct THasStaticStruct : std::false_type
{
};

template<typename T>
struct THasStaticStruct<T, std::void_t<decltype(&T::StaticStruct)>> : std::true_type
{
};

template<typename T, typename = void>
struct THasBaseStructure : std::false_type
{
};

template<typename T>
struct THasBaseStructure<T, std::void_t<decltype(TBaseStructure<T>::Get())>> : std::true_type
{
};

template<typename T>
struct TIsStructSupported : std::bool_constant<
			THasStaticStruct<T>::value || THasBaseStructure<T>::value
		>
{
};

template<typename T, typename = void>
struct TTypeToPropertyType
{
	using PropertyType = void;
};

template<typename T>
struct TTypeToPropertyType<T, std::enable_if_t<
	                           TIsStructSupported<T>::value &&
	                           std::is_class_v<T> &&
	                           !std::is_pointer_v<T>
                           >>
{
	using PropertyType = FStructProperty;
};

#define DECLARE_CPP_TO_PROPERTY_TYPE(CppType, UPropertyType) \
	template<> \
	struct TTypeToPropertyType<CppType> \
	{ \
		using PropertyType = UPropertyType; \
	};

DECLARE_CPP_TO_PROPERTY_TYPE(bool, FBoolProperty)

DECLARE_CPP_TO_PROPERTY_TYPE(int8, FInt8Property)

DECLARE_CPP_TO_PROPERTY_TYPE(uint8, FByteProperty)

DECLARE_CPP_TO_PROPERTY_TYPE(int16, FInt16Property)

DECLARE_CPP_TO_PROPERTY_TYPE(uint16, FUInt16Property)

DECLARE_CPP_TO_PROPERTY_TYPE(int32, FIntProperty)

DECLARE_CPP_TO_PROPERTY_TYPE(uint32, FUInt32Property)

DECLARE_CPP_TO_PROPERTY_TYPE(int64, FInt64Property)

DECLARE_CPP_TO_PROPERTY_TYPE(uint64, FUInt64Property)

DECLARE_CPP_TO_PROPERTY_TYPE(float, FFloatProperty)

DECLARE_CPP_TO_PROPERTY_TYPE(double, FDoubleProperty)

DECLARE_CPP_TO_PROPERTY_TYPE(FString, FStrProperty)

DECLARE_CPP_TO_PROPERTY_TYPE(FName, FNameProperty)

DECLARE_CPP_TO_PROPERTY_TYPE(FText, FTextProperty)

#undef DECLARE_CPP_TO_PROPERTY_TYPE

template<>
struct TTypeToPropertyType<std::nullptr_t>
{
	using PropertyType = FObjectProperty;
};

template<typename T>
struct TTypeToPropertyType<TArray<T>>
{
	using PropertyType = FArrayProperty;
};

template<typename T>
struct TTypeToPropertyType<TSet<T>>
{
	using PropertyType = FSetProperty;
};

template<typename K, typename V>
struct TTypeToPropertyType<TMap<K, V>>
{
	using PropertyType = FMapProperty;
};

template<typename T>
struct TTypeToPropertyType<T*>
{
	using RawObjectType = std::remove_cv_t<T>;
	using PropertyType = std::conditional_t<std::is_base_of_v<UObject, RawObjectType>, FObjectProperty, void>;
};

template<typename T>
struct TTypeToPropertyType<T, std::enable_if_t<std::is_enum_v<T>>>
{
	using PropertyType = std::conditional_t<sizeof(T) == 1, FByteProperty,
	                                        std::conditional_t<sizeof(T) == 2, FInt16Property,
	                                                           std::conditional_t<sizeof(T) == 8, FInt64Property, FIntProperty>>>;
};

template<typename T>
struct TIsPropertyTypeSupported : std::bool_constant<
			!std::is_void_v<typename TTypeToPropertyType<T>::PropertyType>
		>
{
};

#pragma endregion

template<typename T>
UScriptStruct* GetUniversalStruct()
{
	if constexpr (THasBaseStructure<T>::value)
	{
		return TBaseStructure<T>::Get();
	}
	else if constexpr (THasStaticStruct<T>::value)
	{
		return Cast<UScriptStruct>(T::StaticStruct());
	}
	else
	{
		return nullptr;
	}
}

/** 校验反射属性 FProperty 是否与 C++ 目标类型 T 兼容；容器内部元素开启严格内存布局匹配以防强转 UB */
template<typename T, bool bStrictLayout = false>
struct TPropertyMatcher
{
	static bool DoesMatchProperty(const FProperty* P)
	{
		if (!P)
		{
			return false;
		}

		if constexpr (!std::is_void_v<typename TTypeToPropertyType<T>::PropertyType>)
		{
			using PropertyType = typename TTypeToPropertyType<T>::PropertyType;

			if constexpr (std::is_same_v<PropertyType, FStructProperty>)
			{
				if (const FStructProperty* StructProp = CastField<FStructProperty>(P))
				{
					UScriptStruct* ExpectedStruct = GetUniversalStruct<T>();
					return ExpectedStruct && StructProp->Struct == ExpectedStruct;
				}
				return false;
			}
			else if constexpr (std::is_same_v<PropertyType, FObjectProperty>)
			{
				const FObjectProperty* ObjProp = CastField<FObjectProperty>(P);
				if (!ObjProp || !ObjProp->PropertyClass)
				{
					return false;
				}
				if constexpr (std::is_same_v<T, std::nullptr_t>)
				{
					return true;
				}
				else
				{
					using RawObjType = std::remove_cv_t<std::remove_pointer_t<T>>;
					const UClass* ExpectedClass = RawObjType::StaticClass();
					if constexpr (bStrictLayout)
					{
						// 容器元素按指针类型强转拷贝，必须要求 UClass 完全一致或父类容纳子类
						return ObjProp->PropertyClass == ExpectedClass;
					}
					else
					{
						// 顶层标量指针允许继承链上下转型（提取时走 Cast<RawObjType> 运行时校验）
						return ObjProp->PropertyClass->IsChildOf(ExpectedClass) ||
						       ExpectedClass->IsChildOf(ObjProp->PropertyClass);
					}
				}
			}
			else if constexpr (!bStrictLayout && (std::is_same_v<T, float> || std::is_same_v<T, double>))
			{
				// UE5 蓝图实数默认为 double，顶层标量允许 float <-> double 双向安全转换
				return CastField<FFloatProperty>(P) != nullptr || CastField<FDoubleProperty>(P) != nullptr;
			}
			else if constexpr (std::is_enum_v<T>)
			{
				if (CastField<PropertyType>(P))
				{
					return true;
				}
				if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(P))
				{
					if constexpr (std::is_same_v<PropertyType, FByteProperty>)
					{
						return EnumProp->GetElementSize() == sizeof(uint8);
					}
					else if constexpr (std::is_same_v<PropertyType, FInt16Property>)
					{
						return EnumProp->GetElementSize() == sizeof(int16);
					}
					else if constexpr (std::is_same_v<PropertyType, FIntProperty>)
					{
						return EnumProp->GetElementSize() == sizeof(int32);
					}
					else if constexpr (std::is_same_v<PropertyType, FInt64Property>)
					{
						return EnumProp->GetElementSize() == sizeof(int64);
					}
				}
				return false;
			}
			else
			{
				return CastField<PropertyType>(P) != nullptr;
			}
		}
		else
		{
			return false;
		}
	}
};

template<typename ContainedType, bool bStrictLayout>
struct TPropertyMatcher<TArray<ContainedType>, bStrictLayout>
{
	static bool DoesMatchProperty(const FProperty* P)
	{
		const FArrayProperty* ArrayProperty = CastField<FArrayProperty>(P);
		return ArrayProperty && TPropertyMatcher<ContainedType, true>::DoesMatchProperty(ArrayProperty->Inner);
	}
};

template<typename ContainedType, bool bStrictLayout>
struct TPropertyMatcher<TSet<ContainedType>, bStrictLayout>
{
	static bool DoesMatchProperty(const FProperty* P)
	{
		const FSetProperty* SetProperty = CastField<FSetProperty>(P);
		return SetProperty && TPropertyMatcher<ContainedType, true>::DoesMatchProperty(SetProperty->ElementProp);
	}
};

template<typename KeyType, typename ValueType, bool bStrictLayout>
struct TPropertyMatcher<TMap<KeyType, ValueType>, bStrictLayout>
{
	static bool DoesMatchProperty(const FProperty* P)
	{
		const FMapProperty* MapProperty = CastField<FMapProperty>(P);
		return MapProperty &&
		       TPropertyMatcher<KeyType, true>::DoesMatchProperty(MapProperty->KeyProp) &&
		       TPropertyMatcher<ValueType, true>::DoesMatchProperty(MapProperty->ValueProp);
	}
};

class GAMEEVENTSYSTEM_API FGameEventPropertyHelper
{
public:
	template<typename T>
	static constexpr bool IsTypeSupported();

	template<typename T>
	static FProperty* GetCachedPropertyForType();

	template<typename T>
	static FProperty* GetPropertyForType(const UObject* Context, const T& PropertyPtr);

	template<typename... Args, typename Lambda>
	static auto CreatePropertyWrapper(Lambda&& InLambda);

	template<typename Lambda>
	static auto CreatePropertyWrapperFromLambda(Lambda&& InLambda);

#if WITH_EDITOR
	/** 推导 C++ Lambda 形参列表对应的反射属性数组，供编辑器自动感知 C++ 事件签名 */
	template<typename Lambda>
	static void CollectLambdaParameterProperties(TArray<const FProperty*>& OutProperties);
#endif

private:
	template<typename T>
	static FProperty* CreatePropertyForType(FFieldVariant Owner);

#if WITH_EDITOR
	template<typename Lambda, size_t... Indices>
	static void CollectLambdaParameterPropertiesHelper(TArray<const FProperty*>& OutProperties, std::index_sequence<Indices...>)
	{
		OutProperties.Reset();
		OutProperties.Reserve(sizeof...(Indices));
		(OutProperties.Add(GetCachedPropertyForType<std::decay_t<TLambdaArgType<std::decay_t<Lambda>, Indices>>>()), ...);
	}
#endif

	/** 校验全部参数上下文与目标形参类型严格匹配，任一失败即拒绝执行用户 Lambda */
	template<typename... Args, size_t... Indices>
	static bool ValidateVariadicParameters(const TArray<FPropertyContext>& PropertyContexts, std::index_sequence<Indices...>)
	{
		bool bAllValid = true;
		([&]()
		{
			if (!bAllValid)
			{
				return;
			}
			const FPropertyContext& Ctx = PropertyContexts[Indices];
			const FProperty* Prop = Ctx.Property.Get();
			if (!Prop || !Ctx.PropertyPtr)
			{
				GES_LOG_ERROR(TEXT("LambdaListener - Parameter[%zu] has invalid FPropertyContext, aborting callback."), Indices);
				bAllValid = false;
				return;
			}
			if (!TPropertyMatcher<Args>::DoesMatchProperty(Prop))
			{
				GES_LOG_ERROR(TEXT("LambdaListener - Parameter[%zu] type mismatch: expected %s, got %s. Aborting callback."),
				              Indices,
				              GetPropertyNameForType<Args>(),
				              *Prop->GetCPPType());
				bAllValid = false;
			}
		}(), ...);
		return bAllValid;
	}

	template<typename... Args, typename Lambda, size_t... Indices>
	static void ExtractAndInvokeVariadicLambda(Lambda&& InLambda, const TArray<FPropertyContext>& PropertyContexts, std::index_sequence<Indices...>)
	{
		InLambda(ExtractParameterValue<Args>(PropertyContexts[Indices])...);
	}

	template<typename Lambda, size_t... Indices>
	static auto CreatePropertyWrapperFromLambdaHelper(Lambda&& InLambda, std::index_sequence<Indices...>)
	{
		return CreatePropertyWrapper<std::decay_t<TLambdaArgType<std::decay_t<Lambda>, Indices>>...>(std::forward<Lambda>(InLambda));
	}

	/** 从已通过校验的 FPropertyContext 中安全提取目标类型 T（含 float/double 双向安全转换） */
	template<typename T>
	static T ExtractParameterValue(const FPropertyContext& Context)
	{
		const FProperty* Prop = Context.Property.Get();
		if (!Prop || !Context.PropertyPtr)
		{
			return T {};
		}

		if constexpr (std::is_pointer_v<T> && std::is_base_of_v<UObject, std::remove_cv_t<std::remove_pointer_t<T>>>)
		{
			UObject* ObjectPtr = *static_cast<UObject* const*>(Context.PropertyPtr);
			return Cast<std::remove_cv_t<std::remove_pointer_t<T>>>(ObjectPtr);
		}
		else if constexpr (std::is_same_v<T, float>)
		{
			if (const FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(Prop))
			{
				return static_cast<float>(DoubleProp->GetPropertyValue(Context.PropertyPtr));
			}
			return *static_cast<const float*>(Context.PropertyPtr);
		}
		else if constexpr (std::is_same_v<T, double>)
		{
			if (const FFloatProperty* FloatProp = CastField<FFloatProperty>(Prop))
			{
				return static_cast<double>(FloatProp->GetPropertyValue(Context.PropertyPtr));
			}
			return *static_cast<const double*>(Context.PropertyPtr);
		}
		else if constexpr (std::is_enum_v<T>)
		{
			using UnderlyingType = std::underlying_type_t<T>;
			return static_cast<T>(*static_cast<const UnderlyingType*>(Context.PropertyPtr));
		}
		else
		{
			return *static_cast<const T*>(Context.PropertyPtr);
		}
	}

	template<typename T>
	static FProperty* CreateBasicProperty(FFieldVariant Owner, const FString& PropertyName)
	{
		if constexpr (!std::is_void_v<typename TTypeToPropertyType<T>::PropertyType>)
		{
			using PropertyType = typename TTypeToPropertyType<T>::PropertyType;
			PropertyType* Property = new PropertyType(Owner, *PropertyName);

			if constexpr (std::is_same_v<PropertyType, FBoolProperty>)
			{
				Property->SetBoolSize(sizeof(bool), true);
			}

			EPropertyFlags ComputedFlags = CPF_None;

			if constexpr (std::is_arithmetic_v<T> || std::is_enum_v<T>)
			{
				ComputedFlags |= CPF_IsPlainOldData | CPF_NoDestructor;
			}

			if constexpr (TIsZeroConstructType<T>::Value)
			{
				ComputedFlags |= CPF_ZeroConstructor;
			}

			if constexpr (std::is_arithmetic_v<T> || std::is_enum_v<T> ||
			              std::is_same_v<T, FString> || std::is_same_v<T, FName> || std::is_same_v<T, FText>)
			{
				ComputedFlags |= CPF_HasGetValueTypeHash;
			}

			Property->SetPropertyFlags(Property->GetPropertyFlags() | ComputedFlags);

			FArchive DummyArchive;
			Property->Link(DummyArchive);
			return Property;
		}
		else
		{
			return nullptr;
		}
	}

	template<typename T>
	static FProperty* CreateEnumProperty(FFieldVariant Owner, const FString& PropertyName)
	{
		static_assert(std::is_enum_v<T>, "T must be an enum type");

		UEnum* EnumClass = StaticEnum<T>();
		if (EnumClass && IsValid(EnumClass))
		{
			FEnumProperty* EnumProperty = new FEnumProperty(Owner, *PropertyName);
			EnumProperty->SetEnum(EnumClass);

			if constexpr (sizeof(T) == sizeof(uint8))
			{
				FByteProperty* UnderlyingProp = new FByteProperty(EnumProperty, TEXT("UnderlyingType"));
				EnumProperty->AddCppProperty(UnderlyingProp);
			}
			else if constexpr (sizeof(T) == sizeof(uint16))
			{
				FUInt16Property* UnderlyingProp = new FUInt16Property(EnumProperty, TEXT("UnderlyingType"));
				EnumProperty->AddCppProperty(UnderlyingProp);
			}
			else if constexpr (sizeof(T) == sizeof(uint64))
			{
				FUInt64Property* UnderlyingProp = new FUInt64Property(EnumProperty, TEXT("UnderlyingType"));
				EnumProperty->AddCppProperty(UnderlyingProp);
			}
			else
			{
				FUInt32Property* UnderlyingProp = new FUInt32Property(EnumProperty, TEXT("UnderlyingType"));
				EnumProperty->AddCppProperty(UnderlyingProp);
			}

			FArchive DummyArchive;
			EnumProperty->Link(DummyArchive);
			return EnumProperty;
		}

		return CreateBasicProperty<T>(Owner, PropertyName);
	}

	template<typename T>
	static FProperty* CreateStructProperty(FFieldVariant Owner, const FString& PropertyName)
	{
		if constexpr (!std::is_void_v<typename TTypeToPropertyType<T>::PropertyType>)
		{
			UScriptStruct* StructType = GetUniversalStruct<T>();
			if (!StructType)
			{
				return nullptr;
			}

			FStructProperty* Property = new FStructProperty(Owner, *PropertyName);
			Property->Struct = StructType;
			if constexpr (THasBaseStructure<T>::value)
			{
				Property->SetElementSize(sizeof(T));
			}
			else if constexpr (THasStaticStruct<T>::value)
			{
				Property->SetElementSize(StructType->GetStructureSize());
			}

			FArchive DummyArchive;
			Property->Link(DummyArchive);
			return Property;
		}
		else
		{
			return nullptr;
		}
	}

	template<typename T>
	static FProperty* CreateContainerProperty(FFieldVariant Owner, const FString& PropertyName)
	{
		if constexpr (TIsTArray<T>::Value)
		{
			using ElementType = typename T::ElementType;
			FArrayProperty* Property = new FArrayProperty(Owner, *PropertyName);
			FProperty* ElementProperty = CreatePropertyForType<ElementType>(FFieldVariant(Property));

			if (!ElementProperty)
			{
				delete Property;
				return nullptr;
			}

			Property->AddCppProperty(ElementProperty);
			FArchive DummyArchive;
			Property->Link(DummyArchive);

			return Property;
		}
		else if constexpr (TIsTSet<T>::Value)
		{
			using ElementType = typename T::ElementType;
			FSetProperty* Property = new FSetProperty(Owner, *PropertyName);
			FProperty* ElementProperty = CreatePropertyForType<ElementType>(FFieldVariant(Property));

			if (!ElementProperty)
			{
				delete Property;
				return nullptr;
			}

			ElementProperty->SetPropertyFlags(ElementProperty->GetPropertyFlags() | CPF_HasGetValueTypeHash);
			Property->AddCppProperty(ElementProperty);

			FArchive DummyArchive;
			Property->Link(DummyArchive);
			return Property;
		}
		else if constexpr (TIsTMap<T>::Value)
		{
			using KeyType = typename T::KeyType;
			using ValueType = typename T::ValueType;

			FMapProperty* Property = new FMapProperty(Owner, *PropertyName);

			FProperty* KeyProperty = CreatePropertyForType<KeyType>(FFieldVariant(Property));
			FProperty* ValueProperty = CreatePropertyForType<ValueType>(FFieldVariant(Property));

			if (!KeyProperty || !ValueProperty)
			{
				delete KeyProperty;
				delete ValueProperty;
				delete Property;
				return nullptr;
			}

			KeyProperty->SetPropertyFlags(KeyProperty->GetPropertyFlags() | CPF_HasGetValueTypeHash);

			Property->AddCppProperty(KeyProperty);
			Property->AddCppProperty(ValueProperty);

			FArchive DummyArchive;
			Property->Link(DummyArchive);

			return Property;
		}
		else
		{
			return nullptr;
		}
	}

	template<typename T, typename Lambda>
	static void ExtractAndInvokeValue(const void* PropertyPtr, Lambda&& InLambda);

	template<typename T>
	static constexpr const TCHAR* GetBasicTypePropertyName()
	{
		if constexpr (std::is_same_v<T, bool>)
		{
			return TEXT("BoolValue");
		}
		else if constexpr (std::is_same_v<T, int8>)
		{
			return TEXT("Int8Value");
		}
		else if constexpr (std::is_same_v<T, uint8>)
		{
			return TEXT("UInt8Value");
		}
		else if constexpr (std::is_same_v<T, int16>)
		{
			return TEXT("Int16Value");
		}
		else if constexpr (std::is_same_v<T, uint16>)
		{
			return TEXT("UInt16Value");
		}
		else if constexpr (std::is_same_v<T, int32>)
		{
			return TEXT("IntValue");
		}
		else if constexpr (std::is_same_v<T, uint32>)
		{
			return TEXT("UInt32Value");
		}
		else if constexpr (std::is_same_v<T, int64>)
		{
			return TEXT("Int64Value");
		}
		else if constexpr (std::is_same_v<T, uint64>)
		{
			return TEXT("UInt64Value");
		}
		else if constexpr (std::is_same_v<T, float>)
		{
			return TEXT("FloatValue");
		}
		else if constexpr (std::is_same_v<T, double>)
		{
			return TEXT("DoubleValue");
		}
		else if constexpr (std::is_same_v<T, FString>)
		{
			return TEXT("StringValue");
		}
		else if constexpr (std::is_same_v<T, FName>)
		{
			return TEXT("NameValue");
		}
		else if constexpr (std::is_same_v<T, FText>)
		{
			return TEXT("TextValue");
		}
		else
		{
			checkf(false, TEXT("UnknownValue"));
			return TEXT("UnknownValue");
		}
	}

public:
	template<typename T>
	static constexpr const TCHAR* GetPropertyNameForType()
	{
		if constexpr (std::is_enum_v<T>)
		{
			return TEXT("EnumValue");
		}
		else if constexpr (TIsStructSupported<T>::value && std::is_class_v<T> && !std::is_pointer_v<T>)
		{
			return TEXT("StructValue");
		}
		else if constexpr (std::is_same_v<T, std::nullptr_t> ||
		                   (std::is_pointer_v<T> && std::is_base_of_v<UObject, std::remove_cv_t<std::remove_pointer_t<T>>>))
		{
			return TEXT("ObjectValue");
		}
		else if constexpr (TIsTArray<T>::Value)
		{
			return TEXT("ArrayValue");
		}
		else if constexpr (TIsTSet<T>::Value)
		{
			return TEXT("SetValue");
		}
		else if constexpr (TIsTMap<T>::Value)
		{
			return TEXT("MapValue");
		}
		else
		{
			return GetBasicTypePropertyName<T>();
		}
	}
};

template<typename T>
constexpr bool FGameEventPropertyHelper::IsTypeSupported()
{
	return TIsPropertyTypeSupported<T>::value;
}

template<typename T>
FProperty* FGameEventPropertyHelper::CreatePropertyForType(FFieldVariant Owner)
{
	if (!Owner.IsValid())
	{
		return nullptr;
	}

	if constexpr (!std::is_void_v<typename TTypeToPropertyType<T>::PropertyType>)
	{
		using PropertyType = typename TTypeToPropertyType<T>::PropertyType;
		const FString PropertyName = GetPropertyNameForType<T>();

		if constexpr (std::is_same_v<PropertyType, FStructProperty>)
		{
			return CreateStructProperty<T>(Owner, PropertyName);
		}
		else if constexpr (std::is_same_v<PropertyType, FObjectProperty>)
		{
			FObjectProperty* Property = new FObjectProperty(Owner, *PropertyName);
			if constexpr (std::is_same_v<T, std::nullptr_t>)
			{
				Property->SetPropertyClass(UObject::StaticClass());
			}
			else
			{
				Property->SetPropertyClass(std::remove_cv_t<std::remove_pointer_t<T>>::StaticClass());
			}
			FArchive DummyArchive;
			Property->Link(DummyArchive);
			return Property;
		}
		else if constexpr (std::is_same_v<PropertyType, FArrayProperty> ||
		                   std::is_same_v<PropertyType, FSetProperty> ||
		                   std::is_same_v<PropertyType, FMapProperty>)
		{
			return CreateContainerProperty<T>(Owner, PropertyName);
		}
		else if constexpr (std::is_enum_v<T>)
		{
			return CreateEnumProperty<T>(Owner, PropertyName);
		}
		else
		{
			return CreateBasicProperty<T>(Owner, PropertyName);
		}
	}
	else
	{
		return nullptr;
	}
}

template<typename T>
FProperty* FGameEventPropertyHelper::GetCachedPropertyForType()
{
	static std::atomic<FProperty*> CachedProperty { nullptr };
	if (FProperty* Existing = CachedProperty.load(std::memory_order_acquire))
	{
		return Existing;
	}

	return FGameEventPropertyCache::Get().GetOrCreateProperty(
		CachedProperty,
		[]() -> FProperty*
		{
			return CreatePropertyForType<T>(FGameEventPropertyCache::GetPropertyOwner());
		});
}

template<typename T>
FProperty* FGameEventPropertyHelper::GetPropertyForType(const UObject* Context, const T& PropertyPtr)
{
	if (!Context)
	{
		return nullptr;
	}

	return GetCachedPropertyForType<T>();
}

template<typename T, typename Lambda>
void FGameEventPropertyHelper::ExtractAndInvokeValue(const void* PropertyPtr, Lambda&& InLambda)
{
	if constexpr (!std::is_void_v<typename TTypeToPropertyType<T>::PropertyType>)
	{
		using PropertyType = typename TTypeToPropertyType<T>::PropertyType;

		if constexpr (std::is_same_v<PropertyType, FObjectProperty>)
		{
			UObject* ObjectPtr = *static_cast<UObject* const*>(PropertyPtr);
			if constexpr (std::is_same_v<T, std::nullptr_t>)
			{
				InLambda(nullptr);
			}
			else
			{
				T CastedPtr = Cast<std::remove_cv_t<std::remove_pointer_t<T>>>(ObjectPtr);
				InLambda(CastedPtr);
			}
		}
		else if constexpr (std::is_enum_v<T>)
		{
			using UnderlyingType = std::underlying_type_t<T>;
			T Value = static_cast<T>(*static_cast<const UnderlyingType*>(PropertyPtr));
			InLambda(Value);
		}
		else
		{
			T Value = *static_cast<const T*>(PropertyPtr);
			InLambda(Value);
		}
	}
	else
	{
		const T& Value = *static_cast<const T*>(PropertyPtr);
		InLambda(Value);
	}
}

template<typename... Args, typename Lambda>
auto FGameEventPropertyHelper::CreatePropertyWrapper(Lambda&& InLambda)
{
	return [InLambda = std::forward<Lambda>(InLambda)](const TArray<FPropertyContext>& PropertyContexts) mutable -> void
	{
		constexpr size_t ParamCount = sizeof...(Args);

		if constexpr (ParamCount == 0)
		{
			if (PropertyContexts.Num() != 0)
			{
				GES_LOG_WARNING(TEXT("CreatePropertyWrapper - Parameter count mismatch: expected 0, got %d"), PropertyContexts.Num());
				return;
			}
			InLambda();
			return;
		}
		else
		{
			if (PropertyContexts.Num() != static_cast<int32>(ParamCount))
			{
				GES_LOG_WARNING(TEXT("CreatePropertyWrapper - Parameter count mismatch: expected %zu, got %d"),
				                ParamCount,
				                PropertyContexts.Num());
				return;
			}

			// 两阶段派发：必须全部形参通过严格类型校验后才执行用户回调，拒绝喂伪造默认值
			if (!ValidateVariadicParameters<Args...>(PropertyContexts, std::make_index_sequence<ParamCount> {}))
			{
				return;
			}

			ExtractAndInvokeVariadicLambda<Args...>(InLambda, PropertyContexts, std::make_index_sequence<ParamCount> {});
		}
	};
}

template<typename Lambda>
auto FGameEventPropertyHelper::CreatePropertyWrapperFromLambda(Lambda&& InLambda)
{
	return CreatePropertyWrapperFromLambdaHelper(
		std::forward<Lambda>(InLambda),
		std::make_index_sequence<TLambdaArgsCount<std::decay_t<Lambda>>> {}
	);
}

#if WITH_EDITOR
template<typename Lambda>
void FGameEventPropertyHelper::CollectLambdaParameterProperties(TArray<const FProperty*>& OutProperties)
{
	CollectLambdaParameterPropertiesHelper<Lambda>(
		OutProperties,
		std::make_index_sequence<TLambdaArgsCount<std::decay_t<Lambda>>> {}
	);
}
#endif
