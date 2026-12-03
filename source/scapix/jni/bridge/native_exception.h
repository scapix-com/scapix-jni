/*
	scapix/jni/bridge/native_exception.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_BRIDGE_NATIVE_EXCEPTION_H
#define SCAPIX_JNI_BRIDGE_NATIVE_EXCEPTION_H

#include <concepts>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <scapix/jni/throwable.h>
#include <scapix/jni/string.h>
#include <scapix/jni/convert.h>
#include <scapix/jni/fwd/native_method.h>

#if __has_include(<cxxabi.h>)
#include <cxxabi.h>
#endif

namespace scapix::jni {
namespace bridge {
namespace cpp {

class native_exception final
{
public:

	explicit native_exception(std::exception_ptr p) noexcept : ptr(std::move(p)) {}

	[[noreturn]] void rethrow() const
	{
		std::rethrow_exception(ptr);
	}

	void finalize()
	{
		delete this;
	}

	ref<string> message() const
	{
		try
		{
			std::rethrow_exception(ptr);
		}
		catch (const std::exception& e)
		{
			return convert_string::jni(e.what());
		}
		catch (...)
		{
			return convert_string::jni(current_exception_type_name());
		}
	}

private:

	// must be called inside a catch handler
	static std::string current_exception_type_name()
	{
	#if __has_include(<cxxabi.h>)
		if (auto type = abi::__cxa_current_exception_type())
		{
			int status = 0;
			std::unique_ptr<char, decltype(&std::free)> demangled(abi::__cxa_demangle(type->name(), nullptr, nullptr, &status), &std::free);
			return demangled ? demangled.get() : type->name();
		}
	#endif
		return "unknown C++ exception";
	}

	std::exception_ptr ptr;

};

} // namespace cpp

class native_exception : public object<"com/scapix/NativeException", throwable>
{
public:

	using native_methods = jni::native_methods
	<
		class_name,
		native_method("finalize", &cpp::native_exception::finalize),
		native_method("getMessage", &cpp::native_exception::message)
	>;

	cpp::native_exception* cpp() const
	{
		return reinterpret_cast<cpp::native_exception*>(get_field<"ptr", jlong>());
	}

	static local_ref<native_exception> new_object(std::exception_ptr e)
	{
		auto p = std::make_unique<cpp::native_exception>(std::move(e));
		auto obj = jni::new_object<native_exception, void(jlong)>(reinterpret_cast<jlong>(p.get()));
		p.release();
		return obj;
	}

	[[noreturn]] void rethrow() const
	{
		cpp()->rethrow();
	}

};

} // namespace bridge

template <std::same_as<bridge::cpp::native_exception> T>
bridge::cpp::native_exception& convert_this(ref<bridge::native_exception> v)
{
	return *v->cpp();
}

} // namespace scapix::jni

#endif // SCAPIX_JNI_BRIDGE_NATIVE_EXCEPTION_H
