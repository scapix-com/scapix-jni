/*
	scapix/jni/cpp_exception.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_CPP_EXCEPTION_H
#define SCAPIX_JNI_CPP_EXCEPTION_H

#include <concepts>
#include <exception>
#include <memory>
#include <string>
#include <scapix/jni/throwable.h>
#include <scapix/jni/string.h>
#include <scapix/jni/detail/exception.h>
#include <scapix/jni/fwd/native_method.h>

namespace scapix::jni {

class cpp_exception_peer final
{
public:

	explicit cpp_exception_peer(std::exception_ptr p) noexcept : ptr(std::move(p)) {}

	[[noreturn]] void rethrow() const
	{
		std::rethrow_exception(ptr);
	}

	std::string message() const
	{
		return detail::exception_message(ptr);
	}

private:

	std::exception_ptr ptr;

};

// Java exception (com.scapix.CppException) holding C++ exception (peer).

class cpp_exception : public object<"com/scapix/CppException", throwable>
{
	// com.scapix.CppException: static void release(long ptr)
	// Called on cleanup thread (see Cleanup.java).

	static void release(ref<jni::class_>, jlong ptr)
	{
		delete reinterpret_cast<cpp_exception_peer*>(ptr);
	}

public:

	using native_methods = jni::native_methods
	<
		class_name,
		native_method("release", release),
		native_method<ref<string>()>("getMessage", &cpp_exception_peer::message)
	>;

	cpp_exception_peer* peer() const
	{
		return reinterpret_cast<cpp_exception_peer*>(get_field<"ptr", jlong>());
	}

	// C++ exception is owned by Java object, once constructed (see CppException.java).

	static local_ref<cpp_exception> new_object(std::exception_ptr e)
	{
		auto p = std::make_unique<cpp_exception_peer>(std::move(e));
		auto obj = jni::new_object<cpp_exception, void(jlong)>(reinterpret_cast<jlong>(p.get()));
		p.release();
		return obj;
	}

	[[noreturn]] void rethrow() const
	{
		peer()->rethrow();
	}

};

template <std::same_as<cpp_exception_peer> T>
cpp_exception_peer& convert_this(ref<cpp_exception> v)
{
	return *v->peer();
}

} // namespace scapix::jni

#endif // SCAPIX_JNI_CPP_EXCEPTION_H
