/*
	scapix/jni/native_method.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_NATIVE_METHOD_H
#define SCAPIX_JNI_NATIVE_METHOD_H

#include <type_traits>
#include <utility>
#include <scapix/jni/fwd/native_method.h>
#include <scapix/core/tuple.h>
#include <scapix/core/remove_function_qualifiers.h>
#include <scapix/core/fixed_string.h>
#include <scapix/jni/type_traits.h>
#include <scapix/jni/ref.h>
#include <scapix/jni/convert.h>
#include <scapix/jni/signature.h>
#include <scapix/jni/detail/exception.h>
#include <scapix/jni/detail/api/call.h>
#include <scapix/jni/class.h>

namespace scapix::jni {

template <function_pointer Func>
struct jni_native_method
{
	const char* name;
	const char* signature;
	Func fnPtr;

private:

	static void compile_check()
	{
		static_assert(sizeof(JNINativeMethod) == sizeof(jni_native_method), "jni_native_method should be ABI compatible with JNINativeMethod");
	}

};

// for apple clang 15.0.0.15000100
template <typename Func>
jni_native_method(const char*, const char*, Func) -> jni_native_method<Func>;

// native_method_impl

namespace detail {

/*

Java types J (T, primitives) in signatures of native functions called by the JVM, passed as native_t<J>.
JNI value type ref<T> can't be used there: class type can be passed or returned differently than jobject
(for example, Microsoft ABI returns it in memory).

Arguments are borrowed, results are owned (as local references), in both directions:

               argument                        result
C++ -> Java    api::call_arg(j)                api::call_arg(native_result(std::move(j)))
Java -> C++    native_arg<J>(a)                local_ref<T>(h), in api::type<T>

*/

// native_t: object type -> jobject, primitive -> itself, void -> void.

template <typename J>
struct native_type;

template <primitive_return_type J>
struct native_type<J>
{
	using type = J;
};

template <object_type J>
struct native_type<J>
{
	using type = jobject;
};

template <typename J>
using native_t = typename native_type<J>::type;

// Argument of native function: borrowed, JVM keeps ownership.

template <typename J>
param_t<J> native_arg(native_t<J> a) noexcept
{
	return param_t<J>(a);
}

// Result of native method: borrowed reference, or local reference owned by the JNI local frame,
// which is freed by the JVM when the native method returns.
//
// Can only be called by a native method: otherwise there is no frame to free the reference.

template <param_type T>
T native_result(T v) noexcept
{
	return v;
}

template <typename T>
ref<T> native_result(local_ref<T>&& r) noexcept
{
	return r.release();
}

// Global reference is deleted by r: JVM gets new local reference.

template <typename T>
ref<T> native_result(global_ref<T>&& r)
{
	return r.new_local().release();
}

// Type of native_result() for Java type J: ref<T>, primitive, void.

template <java_return_type J>
using native_result_t = typename to_value<J>::param_type;

// Arguments: native type -> JNI value type (native_arg) -> C++ type (convert_cpp), in f.
// Result: C++ type -> JNI value type (convert_jni, native_result) -> native type (call_arg).

template <typename JavaR, typename F>
native_t<JavaR> invoke_native(JNIEnv* env, F&& f)
{
	env_ptr = env;

	try
	{
		if constexpr (std::is_void_v<JavaR>)
			std::forward<F>(f)();
		else
			return api::call_arg(detail::native_result(convert_jni<JavaR>(std::forward<F>(f)())));
	}
	catch (...)
	{
		set_pending_exception(std::current_exception());
	}

	if constexpr (!std::is_void_v<JavaR>)
		return {};
}

template <fixed_string ClassName, native_method_info Info>
struct native_method_impl
{
	template <typename JavaType, typename CppType, bool AndroidCriticalNative = false>
	struct impl;

	template <typename JavaR, typename ...JavaArgs, typename R, typename ...Args, typename Class>
	struct impl<JavaR(JavaArgs...), R(Class::*)(Args...)>
	{
		static native_t<JavaR> func(JNIEnv* env, jobject thiz, native_t<JavaArgs>... args)
		{
			return invoke_native<JavaR>(env, [&]
			{
				decltype(auto) obj = convert_this<Class>(ref<object<ClassName>>(thiz));
				return (obj.*Info.method)(convert_cpp<Args>(detail::native_arg<JavaArgs>(args))...);
			});
		}
	};

	template <typename JavaR, typename ...JavaArgs, typename R, typename ...Args>
	struct impl<JavaR(JavaArgs...), R(Args...)>
	{
		static native_t<JavaR> func(JNIEnv* env, jclass clazz, native_t<JavaArgs>... args)
		{
			return invoke_native<JavaR>(env, [&]
			{
				return Info.method(convert_cpp<Args>(detail::native_arg<JavaArgs>(args))...);
			});
		}
	};

	template <typename JavaR, typename ...JavaArgs, typename R, same_class_as<object<ClassName>> This, typename ...Args>
	struct impl<JavaR(JavaArgs...), R(ref<This>, Args...)>
	{
		static native_t<JavaR> func(JNIEnv* env, jobject thiz, native_t<JavaArgs>... args)
		{
			return invoke_native<JavaR>(env, [&]
			{
				return Info.method(ref<This>(thiz), convert_cpp<Args>(detail::native_arg<JavaArgs>(args))...);
			});
		}
	};

	template <typename JavaR, typename ...JavaArgs, typename R, same_class_as<class_> Class, typename ...Args>
	struct impl<JavaR(JavaArgs...), R(ref<Class>, Args...)>
	{
		static native_t<JavaR> func(JNIEnv* env, jclass clazz, native_t<JavaArgs>... args)
		{
			return invoke_native<JavaR>(env, [&]
			{
				return Info.method(ref<class_>(clazz), convert_cpp<Args>(detail::native_arg<JavaArgs>(args))...);
			});
		}
	};

	template <typename JavaType, typename CppType>
	struct impl<JavaType, CppType, true>
	{
		constexpr static auto func = Info.method;
	};

	static constexpr auto get()
	{
		using java_type = typename decltype(Info)::java_type;
		using cpp_type = typename decltype(Info)::cpp_type;

		return jni_native_method
		{
			Info.name,
			signature_v<java_type>,
			impl<java_type, remove_function_qualifiers_t<std::remove_pointer_t<cpp_type>>, Info.android_critical_native>::func
		};
	}
};

} // namespace detail

template <fixed_string ClassName, native_method_info ...Methods>
class native_methods
{
public:

	static void register_natives()
	{
		object<ClassName>::class_object()->register_natives(reinterpret_cast<const JNINativeMethod*>(&methods), sizeof...(Methods));
	}

private:

	native_methods() = delete;

	static constexpr tuple methods = { detail::native_method_impl<ClassName, Methods>::get()... };

};

} // namespace scapix::jni

#endif // SCAPIX_JNI_NATIVE_METHOD_H
