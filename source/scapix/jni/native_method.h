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

JNI value types (ref<T>, primitives) in signatures of native functions called by the JVM.
ref<T> itself can't be used there: it also holds its scope, so it is not layout compatible with jobject.

Arguments are borrowed, results are owned (as local references), in both directions:

               argument                        result
C++ -> Java    api::call_arg(j)                native_result(std::move(j))
Java -> C++    native_arg<J>(a)                local_ref<T>(h), in api::type<ref<T>>

*/

// native_t: ref<T> -> jobject, primitive -> itself, void -> void.

template <typename J>
struct native_type;

template <primitive_return_type J>
struct native_type<J>
{
	using type = J;
};

template <typename T>
struct native_type<ref<T>>
{
	using type = jobject;
};

template <typename J>
using native_t = typename native_type<J>::type;

// Argument of native function: borrowed, JVM keeps ownership.

template <typename J>
J native_arg(native_t<J> a) noexcept
{
	return J(a);
}

// Result of native function: ownership passes to JVM, as local reference.

template <primitive J>
J native_result(J v) noexcept
{
	return v;
}

template <typename T, scope Scope>
jobject native_result(ref<T, Scope>&& r) noexcept
{
	// Global or weak reference stays with r, which deletes it: JVM gets new local reference.

	if (r.get_scope() == scope::global || r.get_scope() == scope::weak)
		return local_ref<>(r).release();

	// Local reference is deleted by JVM. Non-owning (scope::generic) reference is not ours to delete.

	return r.release();
}

// Arguments: native type -> JNI value type (native_arg) -> C++ type (convert_cpp), in f.
// Result: C++ type -> JNI value type (convert_jni) -> native type (native_result).

template <typename JniR, typename F>
native_t<JniR> invoke_native(JNIEnv* env, F&& f)
{
	env_ptr = env;

	try
	{
		if constexpr (std::is_void_v<JniR>)
			std::forward<F>(f)();
		else
			return detail::native_result(convert_jni<JniR>(std::forward<F>(f)()));
	}
	catch (...)
	{
		set_pending_exception(std::current_exception());
	}

	if constexpr (!std::is_void_v<JniR>)
		return {};
}

template <fixed_string ClassName, native_method_info Info>
struct native_method_impl
{
	template <typename JniType, typename CppType, bool AndroidCriticalNative = false>
	struct impl;

	template <typename JniR, typename ...JniArgs, typename R, typename ...Args, typename Class>
	struct impl<JniR(JniArgs...), R(Class::*)(Args...)>
	{
		static native_t<JniR> func(JNIEnv* env, jobject thiz, native_t<JniArgs>... args)
		{
			return invoke_native<JniR>(env, [&]
			{
				decltype(auto) obj = convert_this<Class>(ref<object<ClassName>>(thiz));
				return (obj.*Info.method)(convert_cpp<Args>(detail::native_arg<JniArgs>(args))...);
			});
		}
	};

	template <typename JniR, typename ...JniArgs, typename R, typename ...Args>
	struct impl<JniR(JniArgs...), R(Args...)>
	{
		static native_t<JniR> func(JNIEnv* env, jclass clazz, native_t<JniArgs>... args)
		{
			return invoke_native<JniR>(env, [&]
			{
				return Info.method(convert_cpp<Args>(detail::native_arg<JniArgs>(args))...);
			});
		}
	};

	template <typename JniR, typename ...JniArgs, typename R, same_class_as<object<ClassName>> This, typename ...Args>
	struct impl<JniR(JniArgs...), R(ref<This>, Args...)>
	{
		static native_t<JniR> func(JNIEnv* env, jobject thiz, native_t<JniArgs>... args)
		{
			return invoke_native<JniR>(env, [&]
			{
				return Info.method(ref<This>(thiz), convert_cpp<Args>(detail::native_arg<JniArgs>(args))...);
			});
		}
	};

	template <typename JniR, typename ...JniArgs, typename R, same_class_as<class_> Class, typename ...Args>
	struct impl<JniR(JniArgs...), R(ref<Class>, Args...)>
	{
		static native_t<JniR> func(JNIEnv* env, jclass clazz, native_t<JniArgs>... args)
		{
			return invoke_native<JniR>(env, [&]
			{
				return Info.method(ref<class_>(clazz), convert_cpp<Args>(detail::native_arg<JniArgs>(args))...);
			});
		}
	};

	template <typename JniType, typename CppType>
	struct impl<JniType, CppType, true>
	{
		constexpr static auto func = Info.method;
	};

	static constexpr auto get()
	{
		using jni_type = typename decltype(Info)::jni_type;
		using cpp_type = typename decltype(Info)::cpp_type;

		return jni_native_method
		{
			Info.name,
			signature_v<jni_type>,
			impl<jni_type, remove_function_qualifiers_t<std::remove_pointer_t<cpp_type>>, Info.android_critical_native>::func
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
