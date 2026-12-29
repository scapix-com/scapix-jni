/*
	scapix/jni/detail/object_impl.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_DETAIL_OBJECT_IMPL_H
#define SCAPIX_JNI_DETAIL_OBJECT_IMPL_H

#include <atomic>
#include <string_view>
#include <type_traits>
#include <utility>
#include <scapix/core/immortal.h>
#include <scapix/core/fixed_string.h>
#include <scapix/jni/detail/api/call.h>
#include <scapix/jni/detail/api/type.h>
#include <scapix/jni/detail/exception.h>
#include <scapix/jni/config.h>
#include <scapix/jni/type_traits.h>
#include <scapix/jni/object_traits.h>
#include <scapix/jni/fwd/ref.h>
#include <scapix/jni/fwd/object.h>
#include <scapix/jni/fwd/class.h>
#include <scapix/jni/element.h>

namespace scapix::jni::detail {

/*

Cache of class object and method/field IDs.

Fast path is one (acquire) load and test, small enough to be inlined everywhere: no guard of function-local static
(on Windows, a TLS access and compare on every call). Cache is constant initialized, so it has no guard either.

Slow path is out of line. It may run concurrently in several threads: init() must return the same value each time.

*/

template <typename T, typename Init>
SCAPIX_JNI_NOINLINE T cache_init(std::atomic<T>& cache, Init init)
{
	T value = init();
	cache.store(value, std::memory_order_release);
	return value;
}

template <typename T, typename Init>
inline T cached(std::atomic<T>& cache, Init init)
{
	T value = cache.load(std::memory_order_acquire);

	if (!value) [[unlikely]]
		value = cache_init(cache, init);

	return value;
}

// Type: Java method signature or Java field type, spelled with Java types (see signature.h).
// Arguments and results are JNI value types: for Java object type T, arguments are ref<T>, results are local_ref<T>.
//
// local_ref<string> s = obj->call_method<"name", string(jint, throwable)>(1, e);

template <fixed_string ClassName>
class object_impl
{
public:

	// alloc_object

	static local_ref<object<ClassName>> alloc_object()
	{
		return check_result<object<ClassName>>(env()->AllocObject(class_object().handle()));
	}

	// new_object

	template <init_method_type Type, typename ...Args>
	static local_ref<object<ClassName>> new_object(Args&&... args)
	{
		return detail::api::call<Type>::template new_object<object<ClassName>>(class_object().handle(), method_id<"<init>", Type>(), std::forward<Args>(args)...);
	}

	template <init_method_type Type, typename ...Args>
	static local_ref<object<ClassName>> new_object(jmethodID id, Args&&... args)
	{
		return detail::api::call<Type>::template new_object<object<ClassName>>(class_object().handle(), id, std::forward<Args>(args)...);
	}

	// call_method

	template <fixed_string Name, method_type Type, typename ...Args>
	auto call_method(Args&&... args) const
	{
		return detail::api::call<Type>::method(handle(), method_id<Name, Type>(), std::forward<Args>(args)...);
	}

	template <method_type Type, typename ...Args>
	auto call_method(jmethodID id, Args&&... args) const
	{
		return detail::api::call<Type>::method(handle(), id, std::forward<Args>(args)...);
	}

	// call_nonvirtual_method

	template <fixed_string Name, method_type Type, typename ...Args>
	auto call_nonvirtual_method(Args&&... args) const
	{
		return detail::api::call<Type>::nonvirtual_method(handle(), class_object().handle(), method_id<Name, Type>(), std::forward<Args>(args)...);
	}

	template <method_type Type, typename ...Args>
	auto call_nonvirtual_method(jmethodID id, Args&&... args) const
	{
		return detail::api::call<Type>::nonvirtual_method(handle(), class_object().handle(), id, std::forward<Args>(args)...);
	}

	// call_static_method

	template <fixed_string Name, method_type Type, typename ...Args>
	static auto call_static_method(Args&&... args)
	{
		return detail::api::call<Type>::static_method(class_object().handle(), static_method_id<Name, Type>(), std::forward<Args>(args)...);
	}

	template <method_type Type, typename ...Args>
	static auto call_static_method(jmethodID id, Args&&... args)
	{
		return detail::api::call<Type>::static_method(class_object().handle(), id, std::forward<Args>(args)...);
	}

	// get_field

	template <fixed_string Name, java_type Type>
	return_t<Type> get_field() const
	{
		return detail::api::type<Type>::get_field(handle(), field_id<Name, Type>());
	}

	template <java_type Type>
	return_t<Type> get_field(jfieldID id) const
	{
		return detail::api::type<Type>::get_field(handle(), id);
	}

	// set_field

	template <fixed_string Name, java_type Type>
	void set_field(param_t<Type> value) const
	{
		detail::api::type<Type>::set_field(handle(), field_id<Name, Type>(), value);
	}

	template <java_type Type>
	void set_field(jfieldID id, param_t<Type> value) const
	{
		detail::api::type<Type>::set_field(handle(), id, value);
	}

	// get_static_field

	template <fixed_string Name, java_type Type>
	static return_t<Type> get_static_field()
	{
		return detail::api::type<Type>::get_static_field(class_object().handle(), static_field_id<Name, Type>());
	}

	template <java_type Type>
	static return_t<Type> get_static_field(jfieldID id)
	{
		return detail::api::type<Type>::get_static_field(class_object().handle(), id);
	}

	// set_static_field

	template <fixed_string Name, java_type Type>
	static void set_static_field(param_t<Type> value)
	{
		detail::api::type<Type>::set_static_field(class_object().handle(), static_field_id<Name, Type>(), value);
	}

	template <java_type Type>
	static void set_static_field(jfieldID id, param_t<Type> value)
	{
		detail::api::type<Type>::set_static_field(class_object().handle(), id, value);
	}

	// reflect

	template <fixed_string Name, method_type Type>
	static local_ref<object<"java/lang/reflect/Executable">> to_reflected_method();

	template <fixed_string Name, method_type Type>
	static local_ref<object<"java/lang/reflect/Executable">> to_reflected_static_method();

	template <fixed_string Name, java_type Type>
	static local_ref<object<"java/lang/reflect/Field">> to_reflected_field();

	template <fixed_string Name, java_type Type>
	static local_ref<object<"java/lang/reflect/Field">> to_reflected_static_field();

	// class_object

	static ref<class_> class_object();

protected:

	object_impl(jobject h) : handle_(h) {}
	jobject handle() const { return handle_; }

private:

	object_impl(const object_impl&) = delete;
	object_impl(object_impl&&) = delete;
	object_impl& operator = (const object_impl&) = delete;
	object_impl& operator = (object_impl&&) = delete;

	// IDs are cached per JNI signature string (not per C++ type),
	// so e.g. all erased<T> variants of a method share one cache.

	template <fixed_string Name, method_type Type>
	static jmethodID method_id() { return method_id<Name, signature_v<Type>>(); }

	template <fixed_string Name, method_type Type>
	static jmethodID static_method_id() { return static_method_id<Name, signature_v<Type>>(); }

	template <fixed_string Name, java_type Type>
	static jfieldID field_id() { return field_id<Name, signature_v<Type>>(); }

	template <fixed_string Name, java_type Type>
	static jfieldID static_field_id() { return static_field_id<Name, signature_v<Type>>(); }

	template <fixed_string Name, fixed_string Signature>
	static jmethodID method_id();

	template <fixed_string Name, fixed_string Signature>
	static jmethodID static_method_id();

	template <fixed_string Name, fixed_string Signature>
	static jfieldID field_id();

	template <fixed_string Name, fixed_string Signature>
	static jfieldID static_field_id();

	jobject handle_;

};

} // namespace scapix::jni::detail

#ifdef SCAPIX_JNI_CACHE_CLASS_LOADER
#include <scapix/jni/class_loader.h>
#else
#include <scapix/jni/class.h>
#endif

namespace scapix::jni::detail {

template <fixed_string ClassName>
template <fixed_string Name, method_type Type>
inline local_ref<object<"java/lang/reflect/Executable">> object_impl<ClassName>::to_reflected_method()
{
	return class_object()->to_reflected_method(method_id<Name, Type>(), false);
}

template <fixed_string ClassName>
template <fixed_string Name, method_type Type>
inline local_ref<object<"java/lang/reflect/Executable">> object_impl<ClassName>::to_reflected_static_method()
{
	return class_object()->to_reflected_method(static_method_id<Name, Type>(), true);
}

template <fixed_string ClassName>
template <fixed_string Name, java_type Type>
inline local_ref<object<"java/lang/reflect/Field">> object_impl<ClassName>::to_reflected_field()
{
	return class_object()->to_reflected_field(field_id<Name, Type>(), false);
}

template <fixed_string ClassName>
template <fixed_string Name, java_type Type>
inline local_ref<object<"java/lang/reflect/Field">> object_impl<ClassName>::to_reflected_static_field()
{
	return class_object()->to_reflected_field(static_field_id<Name, Type>(), true);
}

template <fixed_string ClassName>
inline ref<class_> object_impl<ClassName>::class_object()
{
	static constinit std::atomic<jclass> cache = nullptr;

	// Global reference is created once (by function-local static), never deleted.

	return ref<class_>(cached(cache, []
	{

#ifdef SCAPIX_JNI_CACHE_CLASS_LOADER

		// Java platform classes are always found by FindClass(), and class_loader itself uses
		// java/lang/Thread, java/lang/ClassLoader and java/lang/Class to load other classes.

		if constexpr (std::string_view(ClassName).starts_with("java/"))
		{
			static const immortal<global_ref<class_>> cls(class_::find_class(ClassName).new_global());
			return cls.handle();
		}
		else
		{
			static const immortal<global_ref<class_>> cls(class_loader::find_class(ClassName.replaced('/', '.')).new_global());
			return cls.handle();
		}

#else

		static const immortal<global_ref<class_>> cls(class_::find_class(ClassName).new_global());
		return cls.handle();

#endif

	}));
}

template <fixed_string ClassName>
template <fixed_string Name, fixed_string Signature>
inline jmethodID object_impl<ClassName>::method_id()
{
	static constinit std::atomic<jmethodID> cache = nullptr;
	return cached(cache, [] { return class_object()->get_method_id(Name, Signature); });
}

template <fixed_string ClassName>
template <fixed_string Name, fixed_string Signature>
inline jmethodID object_impl<ClassName>::static_method_id()
{
	static constinit std::atomic<jmethodID> cache = nullptr;
	return cached(cache, [] { return class_object()->get_static_method_id(Name, Signature); });
}

template <fixed_string ClassName>
template <fixed_string Name, fixed_string Signature>
inline jfieldID object_impl<ClassName>::field_id()
{
	static constinit std::atomic<jfieldID> cache = nullptr;
	return cached(cache, [] { return class_object()->get_field_id(Name, Signature); });
}

template <fixed_string ClassName>
template <fixed_string Name, fixed_string Signature>
inline jfieldID object_impl<ClassName>::static_field_id()
{
	static constinit std::atomic<jfieldID> cache = nullptr;
	return cached(cache, [] { return class_object()->get_static_field_id(Name, Signature); });
}

} // namespace scapix::jni::detail

#endif // SCAPIX_JNI_DETAIL_OBJECT_IMPL_H
