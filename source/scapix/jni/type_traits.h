/*
	scapix/jni/type_traits.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_TYPE_TRAITS_H
#define SCAPIX_JNI_TYPE_TRAITS_H

#include <bit>
#include <concepts>
#include <tuple>
#include <type_traits>
#include <scapix/core/fixed_string.h>
#include <scapix/core/meta/any_of.h>
#include <scapix/jni/env.h>
#include <scapix/jni/object_traits.h>
#include <scapix/jni/element.h>
#include <scapix/jni/generics.h>
#include <scapix/jni/fwd/ref.h>
#include <scapix/jni/fwd/array.h>

namespace scapix::jni {

// primitive

template <typename T>
concept primitive =
	std::same_as<T, jboolean> ||
	std::same_as<T, jbyte> ||
	std::same_as<T, jchar> ||
	std::same_as<T, jshort> ||
	std::same_as<T, jint> ||
	std::same_as<T, jlong> ||
	std::same_as<T, jfloat> ||
	std::same_as<T, jdouble>;

template <typename T>
concept primitive_return_type = primitive<T> || std::is_void_v<T>;

// java_integral_type

template <std::integral T>
using java_integral_type = std::tuple_element_t<std::bit_width(sizeof(T)) - 1, std::tuple<jbyte, jshort, jint, jlong>>;

// java_type

template <typename T>
concept java_type = object_type<T> || primitive<T>;

template <typename T>
concept java_return_type = java_type<T> || std::is_void_v<T>;

// array_type

template <typename T>
concept array_type = object_type<T> && class_name_v<T>[0] == '[';

template <typename T>
concept object_array = array_type<T> && (class_name_v<T>[1] == 'L' || class_name_v<T>[1] == '[');

// handle_type

namespace detail {

// Specializations instead of class name comparisons: much faster to compile (especially with MSVC).

template <fixed_string ClassName> struct handle_type_of { using type = void; };
template <> struct handle_type_of<"java/lang/Class"> { using type = jclass; };
template <> struct handle_type_of<"java/lang/String"> { using type = jstring; };
template <> struct handle_type_of<"java/lang/Throwable"> { using type = jthrowable; };
template <> struct handle_type_of<"[Z"> { using type = jbooleanArray; };
template <> struct handle_type_of<"[B"> { using type = jbyteArray; };
template <> struct handle_type_of<"[C"> { using type = jcharArray; };
template <> struct handle_type_of<"[S"> { using type = jshortArray; };
template <> struct handle_type_of<"[I"> { using type = jintArray; };
template <> struct handle_type_of<"[J"> { using type = jlongArray; };
template <> struct handle_type_of<"[F"> { using type = jfloatArray; };
template <> struct handle_type_of<"[D"> { using type = jdoubleArray; };

template <object_type T>
constexpr auto handle_type()
{
	using type = typename handle_type_of<class_name_v<T>>::type;
	using bases = base_classes_t<T>;

	if constexpr (!std::is_void_v<type>) return type();
	else if constexpr (class_name_v<T>[0] == '[') return jobjectArray();
	else if constexpr (std::tuple_size_v<bases> != 0) return handle_type<std::tuple_element_t<0, bases>>();
	else return jobject();
}

} // namespace detail

template <object_type T>
using handle_type_t = decltype(detail::handle_type<T>());

// remove_erased
//
// erased<T, Erasure>          ->  T
// array<erased<T, Erasure>>   ->  array<T>

template <typename T>
struct remove_erased
{
	using type = T;
};

template <typename T>
using remove_erased_t = typename remove_erased<T>::type;

template <typename T, typename Erasure>
struct remove_erased<erased<T, Erasure>>
{
	using type = T;
};

template <typename T>
struct remove_erased<array<T>>
{
	using type = array<remove_erased_t<T>>;
};

// object_convertible_to

namespace detail {

// supertypes
//
// class  ->  base classes
// array  ->  arrays are covariant: array<Integer> -> array<Number> -> array<Object> -> Object

template <typename T>
struct supertypes
{
	using type = base_classes_t<T>;
};

template <typename T>
using supertypes_t = typename supertypes<T>::type;

template <typename Bases>
struct array_supertypes;

template <typename ...B>
struct array_supertypes<std::tuple<B...>>
{
	using type = std::tuple<array<B>...>;
};

template <object_type T>
struct supertypes<array<T>> : array_supertypes<supertypes_t<T>> {};

template <object_type T>
	requires (class_name_v<T> == fixed_string("java/lang/Object"))
struct supertypes<array<T>>
{
	using type = std::tuple<T>;
};

// By class name: ref of the same Java class is convertible regardless of C++ type
// (see same_class_as), including type arguments of generic classes.

template <object_type From, object_type To>
struct is_convertible
{
	template <typename T>
	struct is_base_convertible : is_convertible<T, To> {};

	static constexpr bool value =
		class_name_v<From> == class_name_v<To> ||
		meta::any_of_v<supertypes_t<From>, is_base_convertible>
	;
};

} // namespace detail

template <typename From, typename To>
concept object_convertible_to = object_type<From> && object_type<To> && detail::is_convertible<From, To>::value;

// same_class_as
// Same Java class, regardless of C++ type (for example, object<"java/util/HashMap"> and generated java::util::HashMap).

template <typename T1, typename T2>
concept same_class_as = object_type<T1> && object_type<T2> && class_name_v<T1> == class_name_v<T2>;

// JNI value types: C++ types holding a value of Java type.
//
// param_type: borrowed argument: ref<T>, primitive.
// return_type: result, borrowed or owned: ref<T>, local_ref<T>, global_ref<T>, primitive, void.

template <typename T>
concept param_type = detail::is_ref<T> || primitive<T>;

template <typename T>
concept return_type = ref_type<T> || primitive_return_type<T>;

// java_t
//
// JNI value type                       ->  Java type
//
// ref<T>, local_ref<T>, global_ref<T>  ->  T
// primitive, void                      ->  itself
// local_ref<T>(jint, ref<U>)           ->  T(jint, U)

namespace detail {

template <typename T>
struct to_java;

template <primitive_return_type T>
struct to_java<T>
{
	using type = T;
};

template <typename T>
struct to_java<ref<T>>
{
	using type = T;
};

template <typename T, scope Scope>
struct to_java<owned_ref<T, Scope>>
{
	using type = T;
};

template <typename R, typename ...Args>
struct to_java<R(Args...)>
{
	using type = typename to_java<R>::type(typename to_java<Args>::type...);
};

} // namespace detail

template <typename T>
using java_t = typename detail::to_java<T>::type;

// param_t, return_t, function_t
//
// Java type                ->  JNI value type
//
//                              param_t (borrowed)      return_t (owned)
// T                        ->  ref<T>                  local_ref<T>
// erased<T>                ->  ref<T>                  local_ref<T> (erasure is only a part of signature)
// primitive                ->  itself                  itself
// void                     ->                          void
//
//                              function_t
// T(jint, U)               ->  local_ref<T>(jint, ref<U>)

namespace detail {

template <typename T>
struct to_value;

template <primitive_return_type T>
struct to_value<T>
{
	using param_type = T;
	using return_type = T;
};

template <object_type T>
struct to_value<T>
{
	using param_type = ref<remove_erased_t<T>>;
	using return_type = local_ref<remove_erased_t<T>>;
};

template <typename T>
struct to_function;

template <typename R, typename ...Args>
struct to_function<R(Args...)>
{
	using type = typename to_value<R>::return_type(typename to_value<Args>::param_type...);
};

} // namespace detail

template <java_type T>
using param_t = typename detail::to_value<T>::param_type;

template <java_return_type T>
using return_t = typename detail::to_value<T>::return_type;

template <typename T>
using function_t = typename detail::to_function<T>::type;

// method_type, init_method_type, android_critical_native_method_type
//
// Java method signature, spelled as C++ function type using Java types, not JNI value types:
// string(jint, throwable), not local_ref<string>(jint, ref<throwable>).

namespace detail {

template <typename F>
constexpr bool is_method_type = false;

template <typename R, typename ...Args>
constexpr bool is_method_type<R(Args...)> = java_return_type<R> && (java_type<Args> && ...);

template <typename R, typename ...Args>
constexpr bool is_method_type<R(Args...) noexcept> = is_method_type<R(Args...)>;

template <typename F>
constexpr bool is_init_method_type = false;

template <typename ...Args>
constexpr bool is_init_method_type<void(Args...)> = (java_type<Args> && ...);

template <typename ...Args>
constexpr bool is_init_method_type<void(Args...) noexcept> = is_init_method_type<void(Args...)>;

template <typename F>
constexpr bool is_android_critical_native_method_type = false;

template <typename R, typename ...Args>
constexpr bool is_android_critical_native_method_type<R(Args...)> = primitive_return_type<R> && (primitive<Args> && ...);

template <typename R, typename ...Args>
constexpr bool is_android_critical_native_method_type<R(Args...) noexcept> = is_android_critical_native_method_type<R(Args...)>;

} // namespace detail

template <typename F>
concept method_type = detail::is_method_type<F>;

template <typename F>
concept init_method_type = detail::is_init_method_type<F>;

template <typename F>
concept android_critical_native_method_type = detail::is_android_critical_native_method_type<F>;

} // namespace scapix::jni

#endif // SCAPIX_JNI_TYPE_TRAITS_H
