/*
	scapix/jni/detail/exception.cpp

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#include <exception>
#include <utility>
#include <scapix/jni/detail/exception.h>
#include <scapix/jni/error.h>
#include <scapix/jni/ref.h>
#include <scapix/jni/throwable.h>
#include <scapix/jni/bridge/native_exception.h>
#include <scapix/jni/vm_exception.h>

namespace scapix::jni::detail {

// Java exception -> C++ exception.

[[noreturn]] void throw_vm_exception(jthrowable e)
{
//	env()->ExceptionDescribe();
	env()->ExceptionClear();
	throw vm_exception(local_ref<throwable>(e));
}

/*

Only check for possible (nested) C++ exception (native_exception)
after calling these four JNI function families,
which can throw any exception thrown by executed Java code:

1. call_method
2. call_nonvirtual_method
3. call_static_method
4. new_object

*/

[[noreturn]] void throw_vm_exception_nested(jthrowable e)
{
//	env()->ExceptionDescribe();
	env()->ExceptionClear();

	local_ref<throwable> exception(e);

	if (auto native = exception->instance_of<bridge::native_exception>())
		native->rethrow();

	throw vm_exception(std::move(exception));
}

// JNI functions may report an error without throwing a Java exception.

[[noreturn]] void throw_pending_exception()
{
	check_exception();
	throw error("jni::error: JNI function failed");
}

[[noreturn]] void throw_pending_exception_nested()
{
	check_exception_nested();
	throw error("jni::error: JNI function failed");
}

// C++ exception -> pending Java exception.

void set_pending_native_exception(std::exception_ptr cpp_exception) noexcept
{
	try
	{
		bridge::native_exception::new_object(std::move(cpp_exception))->throw_();
	}
	catch (const vm_exception& e)
	{
		e.get()->throw_();
	}
	catch (...)
	{
		set_pending_runtime_exception("C++ exception");
	}
}

} // namespace scapix::jni::detail
