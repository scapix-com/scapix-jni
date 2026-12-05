/*
	scapix/jni/detail/exception.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_DETAIL_EXCEPTION_H
#define SCAPIX_JNI_DETAIL_EXCEPTION_H

#include <atomic>
#include <exception>
#include <string>
#include <type_traits>
#include <scapix/jni/env.h>
#include <scapix/jni/ref.h>

namespace scapix::jni {

class throwable;

} // namespace scapix::jni

namespace scapix::jni::detail {

// Java exception -> C++ exception.

// NativeException class, set by init() after its native methods are registered:
// before that, no C++ exception can tunnel through Java.
// Global reference of class_object(), never deleted.

inline std::atomic<jclass> native_exception_class = nullptr;

// Throwable.toString() of e (must not be null), or "unknown Java exception" if it fails.

std::string describe(ref<throwable> e);

// Clear pending Java exception (must be pending) and throw it as jni::exception,
// or, if it is NativeException, rethrow C++ exception tunneled through Java.

[[noreturn]] void throw_pending_exception();

// JNI function reported an error: throw jni::exception, with pending Java exception, if any.

[[noreturn]] void throw_failure();

inline void check_exception()
{
	if (env()->ExceptionCheck()) [[unlikely]]
		throw_pending_exception();
}

inline jfieldID check_result(jfieldID id)
{
	if (!id) [[unlikely]]
		throw_failure();

	return id;
}

inline jmethodID check_result(jmethodID id)
{
	if (!id) [[unlikely]]
		throw_failure();

	return id;
}

// RegisterNatives(), PushLocalFrame(), MonitorEnter()

inline jint check_result(jint i)
{
	if (i) [[unlikely]]
		throw_failure();

	return i;
}

// Get<PrimitiveType>ArrayElements(), GetPrimitiveArrayCritical()
// GetStringChars(), GetStringUTFChars(), GetStringCritical()

template <typename T>
	requires std::is_arithmetic_v<T>
inline T* check_result(T* p)
{
	if (!p) [[unlikely]]
		throw_failure();

	return p;
}

template <typename T>
inline local_ref<T> check_result(jobject obj)
{
	if (!obj) [[unlikely]]
		throw_failure();

	return local_ref<T>(obj);
}

struct check_exception_on_destroy
{
	check_exception_on_destroy() = default;
	check_exception_on_destroy(const check_exception_on_destroy&) = delete;
	check_exception_on_destroy& operator = (const check_exception_on_destroy&) = delete;
	~check_exception_on_destroy() noexcept(false) { check_exception(); }
};

// C++ exception -> pending Java exception.

// Message of C++ exception (p must not be null), UTF-8:
// std::exception: "<type>: <what>", followed by "; caused by: <nested message>" if nested.
// Other: "<type>", if available.

std::string exception_message(const std::exception_ptr& p);

// Set pending Java exception for C++ exception p (must not be null). Called from catch handler, must not throw.
// If p is jni::exception with Java exception: set it pending. Otherwise, wrap p in:
// native: NativeException (rethrown as p when it returns to C++), if registered by init().
// Otherwise: RuntimeException with exception_message(p). Used by JNI_OnLoad(): if it fails, JVM may unload
// the library, while NativeException needs its code (getMessage(), finalize()).

void set_pending_exception(std::exception_ptr p, bool native = true) noexcept;

} // namespace scapix::jni::detail

#endif // SCAPIX_JNI_DETAIL_EXCEPTION_H
