/*
	scapix/jni/object.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

// outside of include guard
#include <scapix/jni/detail/object_impl.h>

#ifndef SCAPIX_JNI_OBJECT_H
#define SCAPIX_JNI_OBJECT_H

#include <utility>
#include <scapix/jni/fwd/object.h>
#include <scapix/jni/config.h>

namespace scapix::jni {

// raw_object
// Same Java class as T, with low level interface of object<>.

template <object_type T>
using raw_object = object<class_name_v<T>>;

template <object_type T>
ref<raw_object<T>> raw(ref<T> r SCAPIX_JNI_LIFETIMEBOUND) noexcept
{
	return r;
}

template <object_type T, scope Scope>
ref<raw_object<T>> raw(const owned_ref<T, Scope>& r SCAPIX_JNI_LIFETIMEBOUND) noexcept // see static_pointer_cast
{
	return r;
}

template <object_type T, scope Scope>
owned_ref<raw_object<T>, Scope> raw(owned_ref<T, Scope>&& r) noexcept
{
	return std::move(r);
}

// object

#include <scapix/core/warning/inaccessible_base.h>

template <fixed_string ClassName, typename ...Bases>
class object : private detail::object_impl<ClassName>, public Bases...
{
	using impl = detail::object_impl<ClassName>;

public:

	static constexpr fixed_string class_name = ClassName;
	using base_classes = base_classes_t<object>;
	using handle_type = handle_type_t<object>;

	using impl::alloc_object;
	using impl::new_object;
	using impl::call_method;
	using impl::call_nonvirtual_method;
	using impl::call_static_method;
	using impl::get_field;
	using impl::set_field;
	using impl::get_static_field;
	using impl::set_static_field;
	using impl::to_reflected_method;
	using impl::to_reflected_static_method;
	using impl::to_reflected_field;
	using impl::to_reflected_static_field;
	using impl::class_object;

	template <object_type T>
	[[nodiscard]] bool is_instance_of() const
	{
		return is_instance_of(raw_object<T>::class_object());
	}

	[[nodiscard]] bool is_instance_of(ref<class_> cls) const noexcept
	{
		return detail::env()->IsInstanceOf(handle(), cls.handle());
	}

	// Same reference as T (borrowed), or null if the object is not T. For owner, see also dynamic_pointer_cast().

	template <object_type T>
	[[nodiscard]] ref<T> instance_of() const
	{
		if (is_instance_of<T>())
			return ref<T>(handle());

		return nullptr;
	}

	[[nodiscard]] local_ref<class_> get_object_class() const noexcept
	{
		return local_ref<class_>(detail::env()->GetObjectClass(handle()));
	}

protected:

	handle_type handle() const { return static_cast<handle_type>(impl::handle()); }

private:

	template <typename T>
	friend class ref;

	template <fixed_string, typename ...>
	friend class object;

	object(handle_type h) : impl(h), Bases{h}... {}

};

#include <scapix/core/warning/pop.h>

// Low level: allocates Java object without calling any constructor (fields are zero, not initialized).

template <object_type T>
local_ref<T> alloc_object()
{
	return raw_object<T>::alloc_object();
}

// Low level: calls Java constructor with signature Type.

template <object_type T, init_method_type Type, typename ...Args>
local_ref<T> new_object(Args&&... args)
{
	return raw_object<T>::template new_object<Type>(std::forward<Args>(args)...);
}

// Calls T::new_object(args...).

template <object_type T, typename ...Args>
auto new_object(Args&&... args) requires requires { element_type_t<T>::new_object(std::forward<Args>(args)...); }
{
	return element_type_t<T>::new_object(std::forward<Args>(args)...);
}

} // namespace scapix::jni

#include <scapix/jni/compare.h>

#endif // SCAPIX_JNI_OBJECT_H
