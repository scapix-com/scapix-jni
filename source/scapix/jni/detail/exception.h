/*
	scapix/jni/detail/exception.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_DETAIL_EXCEPTION_H
#define SCAPIX_JNI_DETAIL_EXCEPTION_H

#include <exception>
#include <string>
#include <type_traits>
#include <scapix/jni/env.h>
#include <scapix/jni/ref.h>

namespace scapix::jni::detail {

// Java exception -> C++ exception.

// Throw pending Java exception (e must not be null).

[[noreturn]] void throw_vm_exception(jthrowable e);
[[noreturn]] void throw_vm_exception_nested(jthrowable e);

// JNI function reported an error: throw pending Java exception, if any, otherwise jni::error.

[[noreturn]] void throw_pending_exception();
[[noreturn]] void throw_pending_exception_nested();

inline void check_exception()
{
	if (jthrowable e = env()->ExceptionOccurred()) [[unlikely]]
		throw_vm_exception(e);
}

inline void check_exception_nested()
{
	if (jthrowable e = env()->ExceptionOccurred()) [[unlikely]]
		throw_vm_exception_nested(e);
}

inline jfieldID check_result(jfieldID id)
{
	if (!id) [[unlikely]]
		throw_pending_exception();

	return id;
}

inline jmethodID check_result(jmethodID id)
{
	if (!id) [[unlikely]]
		throw_pending_exception();

	return id;
}

// RegisterNatives()

inline jint check_result(jint i)
{
	if (i) [[unlikely]]
		throw_pending_exception();

	return i;
}

// Get<PrimitiveType>ArrayElements(), GetPrimitiveArrayCritical()
// GetStringChars(), GetStringUTFChars(), GetStringCritical()

template <typename T>
	requires std::is_arithmetic_v<T>
inline T* check_result(T* p)
{
	if (!p) [[unlikely]]
		throw_pending_exception();

	return p;
}

template <typename T>
inline local_ref<T> check_result(jobject obj)
{
	if (!obj) [[unlikely]]
		throw_pending_exception();

	return local_ref<T>(obj);
}

template <typename T>
inline local_ref<T> check_result_nested(jobject obj)
{
	if (!obj) [[unlikely]]
		throw_pending_exception_nested();

	return local_ref<T>(obj);
}

struct check_exception_on_destroy
{
	check_exception_on_destroy() = default;
	~check_exception_on_destroy() noexcept(false) { check_exception(); }

	check_exception_on_destroy(const check_exception_on_destroy&) = delete;
	check_exception_on_destroy(check_exception_on_destroy&&) = delete;
	check_exception_on_destroy& operator = (const check_exception_on_destroy&) = delete;
	check_exception_on_destroy& operator = (check_exception_on_destroy&&) = delete;
};

struct check_exception_nested_on_destroy
{
	check_exception_nested_on_destroy() = default;
	~check_exception_nested_on_destroy() noexcept(false) { check_exception_nested(); }

	check_exception_nested_on_destroy(const check_exception_nested_on_destroy&) = delete;
	check_exception_nested_on_destroy(check_exception_nested_on_destroy&&) = delete;
	check_exception_nested_on_destroy& operator = (const check_exception_nested_on_destroy&) = delete;
	check_exception_nested_on_destroy& operator = (check_exception_nested_on_destroy&&) = delete;
};

// C++ exception -> pending Java exception.

// Message of C++ exception (p must not be null), UTF-8:
// std::exception: "<type>: <what>", followed by "; caused by: <nested message>" if nested.
// Other: "<type>", if available.

std::string exception_message(const std::exception_ptr& p);

// Called from catch handler, must not throw.
// cpp_exception must not be vm_exception: catch it first and set its original Java exception pending.

// RuntimeException: when NativeException can't be used (in JNI_OnLoad() its native methods may not be registered yet).

void set_pending_runtime_exception(std::exception_ptr cpp_exception) noexcept;

// NativeException: wraps C++ exception.

void set_pending_native_exception(std::exception_ptr cpp_exception) noexcept;

} // namespace scapix::jni::detail

#endif // SCAPIX_JNI_DETAIL_EXCEPTION_H
