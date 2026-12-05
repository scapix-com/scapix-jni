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
#include <scapix/jni/exception.h>
#include <scapix/jni/ref.h>
#include <scapix/jni/throwable.h>
#include <scapix/jni/string.h>
#include <scapix/jni/convert.h>
#include <scapix/jni/bridge/native_exception.h>

#if __has_include(<cxxabi.h>)
#include <cxxabi.h>
#endif

namespace scapix::jni::detail {

// Java exception -> C++ exception.

// Not reentrant: toString() throwing creates another jni::exception, which gets fallback without calling toString() again.

std::string describe(ref<throwable> e)
{
	thread_local bool active = false;
	std::string s;

	if (!std::exchange(active, true))
	{
		try
		{
			s = convert_cpp<std::string>(e->call_method<"toString", ref<string>()>());
		}
		catch (...)
		{
		}

		active = false;
	}

	return s.empty() ? "unknown Java exception" : s;
}

[[noreturn]] void throw_pending_exception()
{
//	env()->ExceptionDescribe();
	local_ref<throwable> e(env()->ExceptionOccurred());
	env()->ExceptionClear();

	if (jclass cls = native_exception_class; cls && env()->IsInstanceOf(e.handle(), cls))
		ref<bridge::native_exception>(e.handle())->rethrow();

	throw jni::exception(e);
}

// JNI functions may report an error without throwing a Java exception.

[[noreturn]] void throw_failure()
{
	check_exception();
	throw jni::exception("JNI function failed");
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

// If p is jni::exception with Java exception, set it pending.

bool set_pending_java_exception(const std::exception_ptr& p) noexcept
{
	try
	{
		std::rethrow_exception(p);
	}
	catch (const jni::exception& e)
	{
		if (auto t = e.throwable())
		{
			t->throw_();
			return true;
		}
	}
	catch (...)
	{
	}

	return false;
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

void set_pending_exception(std::exception_ptr p, bool native) noexcept
{
	using runtime_exception = object<"java/lang/RuntimeException", throwable>;

	if (set_pending_java_exception(p))
		return;

	try
	{
		if (native && native_exception_class)
			bridge::native_exception::new_object(std::move(p))->throw_();
		else
			new_object<runtime_exception, void(ref<string>)>(convert_string::jni(exception_message(p)))->throw_();
	}
	catch (...)
	{
		// Wrapping failed: set pending Java exception of failure, if any, otherwise last resort, raw JNI only.

		if (!set_pending_java_exception(std::current_exception()))
			if (jclass cls = env()->FindClass("java/lang/RuntimeException"))
				env()->ThrowNew(cls, "C++ exception");
	}
}

} // namespace scapix::jni::detail
