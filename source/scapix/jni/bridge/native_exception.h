/*
	scapix/jni/bridge/native_exception.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_BRIDGE_NATIVE_EXCEPTION_H
#define SCAPIX_JNI_BRIDGE_NATIVE_EXCEPTION_H

#include <concepts>
#include <exception>
#include <memory>
#include <string>
#include <scapix/jni/throwable.h>
#include <scapix/jni/string.h>
#include <scapix/jni/detail/exception.h>
#include <scapix/jni/fwd/native_method.h>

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

	std::string message() const
	{
		return detail::exception_message(ptr);
	}

private:

	std::exception_ptr ptr;

};

class native_exception : public object<"com/scapix/NativeException", throwable>
{
public:

	using native_methods = jni::native_methods
	<
		class_name,
		native_method("finalize", &native_exception_peer::finalize),
		native_method<ref<string>()>("getMessage", &native_exception_peer::message)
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
