/*
	scapix/jni/detail/api/call.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_DETAIL_API_CALL_H
#define SCAPIX_JNI_DETAIL_API_CALL_H

#include <scapix/jni/detail/api/type.h>
#include <scapix/jni/detail/exception.h>
#include <scapix/jni/ref.h>
#include <scapix/jni/type_traits.h>

namespace scapix::jni::detail::api {

template <typename T, scope Scope>
constexpr jobject call_arg(const jni::ref<T, Scope>& v) noexcept
{
	return v.handle();
}

template <primitive T>
constexpr T call_arg(T v) noexcept
{
	return v;
}

// Java method signature: Java types, arguments and results are JNI value types (param_t, return_t).

template <typename T>
struct call;

template <typename R, typename ...Args>
struct call<R(Args...)>
{
	static return_t<R> method(jobject obj, jmethodID id, const param_t<Args>&... args)
	{
		scoped_exception_check check;
		return type<R>::call_method(obj, id, api::call_arg(args)...);
	}

	static return_t<R> nonvirtual_method(jobject obj, jclass cls, jmethodID id, const param_t<Args>&... args)
	{
		scoped_exception_check check;
		return type<R>::call_nonvirtual_method(obj, cls, id, api::call_arg(args)...);
	}

	static return_t<R> static_method(jclass cls, jmethodID id, const param_t<Args>&... args)
	{
		scoped_exception_check check;
		return type<R>::call_static_method(cls, id, api::call_arg(args)...);
	}

	template <typename T>
	static local_ref<T> new_object(jclass cls, jmethodID id, const param_t<Args>&... args)
	{
		return check_result<T>(env()->NewObject(cls, id, api::call_arg(args)...));
	}
};

} // namespace scapix::jni::detail::api

#endif // SCAPIX_JNI_DETAIL_API_CALL_H
