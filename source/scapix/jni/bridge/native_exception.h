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

class native_exception_peer final
{
public:

	explicit native_exception_peer(std::exception_ptr p) noexcept : ptr(std::move(p)) {}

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

class native_exception : public object<"com/scapix/NativeException", throwable>
{
public:

	using native_methods = jni::native_methods
	<
		class_name,
		native_method("finalize", &native_exception_peer::finalize),
		native_method("getMessage", &native_exception_peer::message)
	>;

	native_exception_peer* get_peer() const
	{
		return reinterpret_cast<native_exception_peer*>(get_field<"ptr", jlong>());
	}

	static local_ref<native_exception> new_object(std::exception_ptr e)
	{
		auto p = std::make_unique<native_exception_peer>(std::move(e));
		auto obj = jni::new_object<native_exception, void(jlong)>(reinterpret_cast<jlong>(p.get()));
		p.release();
		return obj;
	}

	[[noreturn]] void rethrow() const
	{
		get_peer()->rethrow();
	}

};

} // namespace bridge

template <std::same_as<bridge::native_exception_peer> T>
bridge::native_exception_peer& convert_this(ref<bridge::native_exception> v)
{
	return *v->get_peer();
}

} // namespace scapix::jni

#endif // SCAPIX_JNI_BRIDGE_NATIVE_EXCEPTION_H
