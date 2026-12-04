/*
	scapix/jni/detail/exception.cpp

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#include <cassert>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <scapix/jni/detail/exception.h>
#include <scapix/jni/error.h>
#include <scapix/jni/ref.h>
#include <scapix/jni/throwable.h>
#include <scapix/jni/string.h>
#include <scapix/jni/convert.h>
#include <scapix/jni/bridge/native_exception.h>
#include <scapix/jni/vm_exception.h>

#if __has_include(<cxxabi.h>)
#include <cxxabi.h>
#endif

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

namespace {

std::string type_name(const std::type_info& type)
{
#if __has_include(<cxxabi.h>)

	int status = 0;
	std::unique_ptr<char, decltype(&std::free)> demangled(abi::__cxa_demangle(type.name(), nullptr, nullptr, &status), &std::free);
	return demangled ? demangled.get() : type.name();

#else

	// MSVC: human readable, like "class std::runtime_error"

	std::string_view name = type.name();

	for (std::string_view prefix : {"class ", "struct "})
	{
		if (name.starts_with(prefix))
		{
			name.remove_prefix(prefix.size());
			break;
		}
	}

	return std::string(name);

#endif
}

// Last resort, raw JNI only.

void set_pending_fallback_exception() noexcept
{
	if (jclass cls = env()->FindClass("java/lang/RuntimeException"))
		env()->ThrowNew(cls, "C++ exception");
}

} // namespace

std::string exception_message(const std::exception_ptr& p)
{
	assert(p);

	try
	{
		std::rethrow_exception(p);
	}
	catch (const std::exception& e)
	{
		std::string message = type_name(typeid(e)) + ": " + e.what();

		if (auto nested = dynamic_cast<const std::nested_exception*>(&e); nested && nested->nested_ptr())
			message += "; caused by: " + exception_message(nested->nested_ptr());

		return message;
	}
	catch (...)
	{
	#if __has_include(<cxxabi.h>)
		if (auto type = abi::__cxa_current_exception_type())
			return type_name(*type);
	#endif
		return "unknown C++ exception";
	}
}

void set_pending_runtime_exception(std::exception_ptr cpp_exception) noexcept
{
	using runtime_exception = object<"java/lang/RuntimeException", throwable>;

	try
	{
		new_object<runtime_exception, void(ref<string>)>(convert_string::jni(exception_message(cpp_exception)))->throw_();
	}
	catch (const vm_exception& e)
	{
		e.get()->throw_();
	}
	catch (...)
	{
		set_pending_fallback_exception();
	}
}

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
		set_pending_fallback_exception();
	}
}

} // namespace scapix::jni::detail
