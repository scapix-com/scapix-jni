/*
	scapix/jni/fwd/native_method.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_FWD_NATIVE_METHOD_H
#define SCAPIX_JNI_FWD_NATIVE_METHOD_H

#include <cstddef>
#include <type_traits>
#include <scapix/core/type_traits.h>
#include <scapix/core/function_traits.h>
#include <scapix/core/fixed_string.h>
#include <scapix/core/remove_function_qualifiers.h>
#include <scapix/jni/type_traits.h>
#include <scapix/jni/fwd/class.h>

namespace scapix::jni {

namespace detail {

// Java signature of C++ function with JNI value types: parameters ref<T>, result ref<T>, local_ref<T> or global_ref<T> -> T.
// Erasure can't be deduced (ref<T> is a value of both T and erased<T>): signature using erased<T> must be specified.

template <typename T>
struct deduce_signature;

template <class_type Class, return_type R, param_type... Args>
struct deduce_signature<R(Class::*)(Args...)>
{
	using type = java_t<R(Args...)>;
};

template <return_type R, object_type T, param_type... Args>
struct deduce_signature<R(ref<T>, Args...)>
{
	using type = java_t<R(Args...)>;
};

template <typename Signature>
struct prepend_ref_impl {};

template <typename R, typename... Args>
struct prepend_ref_impl<R(Args...)>
{
	template <object_type T>
	using type = R(ref<T>, Args...);
};

template <typename R, typename... Args>
struct prepend_ref_impl<R(Args...) noexcept>
{
	template <object_type T>
	using type = R(ref<T>, Args...) noexcept;
};

template <typename Signature, typename T>
using prepend_ref = typename prepend_ref_impl<Signature>::template type<T>;

// Result type of function type, function pointer or member function pointer (with any qualifiers).

template <typename F>
using function_result_t = typename function_traits<remove_function_qualifiers_t<member_pointer_type_t<std::remove_pointer_t<F>>>>::return_type;

// Java method returns void if and only if C++ function does:
// native method can't make up a result for Java, or silently discard C++ result.

template <typename JavaType, typename CppType>
concept same_void_result = std::is_void_v<function_result_t<JavaType>> == std::is_void_v<function_result_t<CppType>>;

} // namespace detail

template <typename CppType>
using deduce_signature = typename detail::deduce_signature<remove_function_qualifiers_t<std::remove_pointer_t<CppType>>>::type;

// native_method_info

template <method_type JavaType, typename CppType, std::size_t N, bool AndroidCriticalNative = false>
	requires detail::same_void_result<JavaType, CppType>
struct native_method_info
{
	using java_type = JavaType;
	using cpp_type = CppType;
	constexpr static bool android_critical_native = AndroidCriticalNative;

	fixed_string<char, N> name;
	cpp_type method;
};

template <fixed_string ClassName, native_method_info ...Methods>
class native_methods;

namespace detail {

// Not named native_method: argument-dependent lookup would find it (parameter and result types can have base classes in namespace detail).

template <method_type JavaType, bool AndroidCriticalNative = false>
constexpr auto make_native_method_info(compile_time_string auto&& name, auto ptr)
{
	return native_method_info<JavaType, decltype(ptr), string_size<decltype(name)>(), AndroidCriticalNative>{name, ptr};
}

} // namespace detail

// native_method

// For an instance method, the first parameter must be ref<object<"com/example/MyClass">> (or compatible).
// For a static method, the first parameter must be ref<class_> (or compatible).
//
// JavaType is Java signature, spelled with Java types: string(jint, throwable).
// CppType is C++ signature, without the first parameter described above: std::string(int, ref<throwable>).
//
// Object parameters are ref<T> (borrowed from Java) or C++ types.
// Object result is local_ref<T>, global_ref<T>, C++ type, or ref<T>: borrowed, for example a parameter returned as is.
//
// If all C++ parameters and result are JNI value types (ref<T>, local_ref<T> result, primitives), Java signature can be deduced.
// If you omit ref<class_> first parameter for a static method or use any C++ type parameters, you must specify Java signature.
// Additionally, you can specify C++ signature to select overload.

// Both types specified - use CppType to select overload.

template <method_type JavaType, function_type CppType, object_type T>
constexpr auto native_method(compile_time_string auto&& name, detail::prepend_ref<CppType, T>* ptr)
{
	return detail::make_native_method_info<JavaType>(name, ptr);
}

template <method_type JavaType, function_type CppType, class_type Class>
constexpr auto native_method(compile_time_string auto&& name, std::type_identity_t<CppType> Class::* ptr)
{
	return detail::make_native_method_info<JavaType>(name, ptr);
}

// Only JavaType specified - use JavaType to select overload (with parameters ref<T> and result local_ref<T>, see function_t).

template <method_type JavaType, object_type T>
constexpr auto native_method(compile_time_string auto&& name, detail::prepend_ref<function_t<JavaType>, T>* ptr)
{
	return detail::make_native_method_info<JavaType>(name, ptr);
}

template <method_type JavaType, class_type Class>
constexpr auto native_method(compile_time_string auto&& name, std::type_identity_t<function_t<JavaType>> Class::* ptr)
{
	return detail::make_native_method_info<JavaType>(name, ptr);
}

// static without ref<class_> parameter
// Accepts any single function or selects overload based on CppType (which defaults to JNI value types of JavaType).

template <method_type JavaType, function_type CppType = function_t<JavaType>, typename Ptr = std::add_pointer_t<CppType>>
constexpr auto native_method(compile_time_string auto&& name, Ptr ptr)
{
	return detail::make_native_method_info<JavaType>(name, ptr);
}

// No types specified - only works if signature can be deduced and only for single overload.

constexpr auto native_method(compile_time_string auto&& name, auto ptr)
{
	return detail::make_native_method_info<deduce_signature<decltype(ptr)>>(name, ptr);
}

// Android method marked @CriticalNative
// https://developer.android.com/reference/dalvik/annotation/optimization/CriticalNative

template <android_critical_native_method_type Type>
constexpr auto android_critical_native_method(compile_time_string auto&& name, Type* ptr)
{
	return detail::make_native_method_info<remove_function_qualifiers_t<Type>, true>(name, ptr);
}

} // namespace scapix::jni

#endif // SCAPIX_JNI_FWD_NATIVE_METHOD_H
