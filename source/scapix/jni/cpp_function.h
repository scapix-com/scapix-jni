/*
	scapix/jni/cpp_function.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_CPP_FUNCTION_H
#define SCAPIX_JNI_CPP_FUNCTION_H

#include <concepts>
#include <functional>
#include <memory>
#include <utility>
#include <type_traits>
#include <scapix/jni/object.h>
#include <scapix/jni/functional_interface.h>
#include <scapix/jni/convert.h>
#include <scapix/jni/native_method.h>

namespace scapix::jni {

class cpp_function_peer
{
public:

	virtual ~cpp_function_peer() = default;

	// Returns this as F, if it is F (without RTTI).

	template <typename F>
	F* target() noexcept
	{
		return type() == &F::type_tag ? static_cast<F*>(this) : nullptr;
	}

private:

	virtual const void* type() const noexcept = 0;

};

// Native method of Java functional interface with Java signature Jni.
// Java class of the interface calls C++ functions of any C++ signature
// (different C++ signatures can have the same Java signature).

template <typename Jni>
class cpp_function_peer_of;

// call() is the native method: owned result is released to its JNI local frame (see detail::native_result).

template <typename JavaR, typename ...JavaArgs>
class cpp_function_peer_of<JavaR(JavaArgs...)> : public cpp_function_peer
{
public:

	virtual detail::native_result_t<JavaR> call(param_t<JavaArgs>... args) = 0;

};

template <typename Jni, typename Cpp>
class cpp_function_peer_impl;

template <typename JavaR, typename ...JavaArgs, typename R, typename ...Args>
class cpp_function_peer_impl<JavaR(JavaArgs...), R(Args...)> final : public cpp_function_peer_of<JavaR(JavaArgs...)>
{
public:

	cpp_function_peer_impl(std::function<R(Args...)>&& f) : func(std::move(f)) {}

	detail::native_result_t<JavaR> call(param_t<JavaArgs>... args) override
	{
		if constexpr (std::is_void_v<JavaR>)
			func(convert_cpp<Args>(args)...);
		else
			return detail::native_result(convert_jni<JavaR>(func(convert_cpp<Args>(args)...)));
	}

	const std::function<R(Args...)>& get() const noexcept { return func; }

private:

	friend class cpp_function_peer;

	static constexpr char type_tag = 0;

	const void* type() const noexcept override { return &type_tag; }

	std::function<R(Args...)> func;

};

// Java object (com.scapix.CppFunction) calling C++ std::function (peer).

class cpp_function : public object<"com/scapix/CppFunction">
{
	// com.scapix.CppFunction: static void release(long ptr)
	// Called on cleanup thread (see Cleanup.java).

	static void release(ref<jni::class_>, jlong ptr)
	{
		delete reinterpret_cast<cpp_function_peer*>(ptr);
	}

public:

	using native_methods = jni::native_methods
	<
		class_name,
		native_method("release", release)
	>;

	cpp_function_peer* peer() const
	{
		return reinterpret_cast<cpp_function_peer*>(get_field<"ptr", jlong>());
	}

};

// Java class InterfaceClassName + "Impl": implements Java functional interface by calling C++ function.
// One Java class for all C++ signatures of the interface.

template <fixed_string InterfaceClassName, typename Jni, fixed_string Name = "call">
class cpp_function_impl;

template <fixed_string InterfaceClassName, typename JavaR, typename ...JavaArgs, fixed_string Name>
class cpp_function_impl<InterfaceClassName, JavaR(JavaArgs...), Name> : public object<InterfaceClassName + "Impl",
	cpp_function,
	functional_interface<InterfaceClassName, JavaR(JavaArgs...), Name>>
{
public:

	using native_methods = jni::native_methods
	<
		cpp_function_impl::object::class_name,
		native_method<JavaR(JavaArgs...)>(Name, &cpp_function_peer_of<JavaR(JavaArgs...)>::call) // not deduced: can use erased<T>
	>;

	// Java object is allocated without calling constructors, then owns C++ function once attached (see CppFunction.java).

	template <typename R, typename ...Args>
	static local_ref<cpp_function_impl> new_object(std::function<R(Args...)>&& func)
	{
		std::unique_ptr<cpp_function_peer> p = std::make_unique<cpp_function_peer_impl<JavaR(JavaArgs...), R(Args...)>>(std::move(func));
		auto obj = jni::alloc_object<cpp_function_impl>();
		ref<cpp_function>(obj)->call_method<"attach", void(jlong)>(reinterpret_cast<jlong>(p.get()));
		p.release();
		return obj;
	}

};

template <std::derived_from<cpp_function_peer> T, typename J>
T& convert_this(ref<J> x)
{
	return *static_cast<T*>(static_pointer_cast<cpp_function>(x)->peer());
}

// Round trip unwraps instead of wrapping again:
// C++ -> Java -> C++ returns (a copy of) the original std::function,
// Java -> C++ -> Java returns the original Java object.

template <fixed_string ClassName, typename JavaR, typename ...JavaArgs, fixed_string Name, typename R, typename ...Args>
struct convert<functional_interface<ClassName, JavaR(JavaArgs...), Name>, std::function<R(Args...)>>
{
	using java_interface = functional_interface<ClassName, JavaR(JavaArgs...), Name>;

	// std::function target calling Java object.
	// Shared: std::function target must be copyable, and copies don't call JNI.

	struct java_function
	{
		R operator()(Args&&... args) const
		{
			if constexpr (std::is_void_v<R>)
				return (*obj)->call(convert_jni<JavaArgs>(std::forward<Args>(args))...);
			else
				return convert_cpp<R>((*obj)->call(convert_jni<JavaArgs>(std::forward<Args>(args))...));
		}

		std::shared_ptr<const global_ref<java_interface>> obj;
	};

	static std::function<R(Args...)> cpp(ref<java_interface> i)
	{
		if (i->template is_instance_of<cpp_function>())
			if (auto f = static_pointer_cast<cpp_function>(i)->peer()->template target<cpp_function_peer_impl<JavaR(JavaArgs...), R(Args...)>>())
				return f->get();

		return java_function{ std::make_shared<const global_ref<java_interface>>(i.new_global()) };
	}

	static local_ref<java_interface> jni(std::function<R(Args...)> f)
	{
		if (!f)
			return nullptr;

		if (auto c = f.template target<java_function>())
			return c->obj->new_local();

		return new_object<cpp_function_impl<ClassName, JavaR(JavaArgs...), Name>>(std::move(f));
	}
};

} // namespace scapix::jni

#endif // SCAPIX_JNI_CPP_FUNCTION_H
