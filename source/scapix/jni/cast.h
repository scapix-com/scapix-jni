/*
	scapix/jni/cast.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_CAST_H
#define SCAPIX_JNI_CAST_H

#include <utility>
#include <scapix/jni/ref.h>
#include <scapix/jni/object.h>
#include <scapix/jni/config.h>

namespace scapix::jni {

// The same reference as T: borrowed from ref or named owner, or taken over from moved (or temporary) owner.
//
// Named owner has its own overload only for lifetime diagnostics: with ref<Y> parameter,
// MSVC /analyze binds the result to the parameter (temporary ref) instead of the owner.

template <typename T, typename Y>
inline ref<T> static_pointer_cast(ref<Y> r SCAPIX_JNI_LIFETIMEBOUND) noexcept
{
	return ref<T>(r.handle());
}

template <typename T, typename Y, scope Scope>
inline ref<T> static_pointer_cast(const owned_ref<Y, Scope>& r SCAPIX_JNI_LIFETIMEBOUND) noexcept
{
	return ref<T>(r.handle());
}

template <typename T, typename Y, scope Scope>
inline owned_ref<T, Scope> static_pointer_cast(owned_ref<Y, Scope>&& r) noexcept
{
	return owned_ref<T, Scope>(r.release().handle());
}

// Null if the object is not T. Moved owner then keeps its reference.

template <typename T, typename Y>
inline ref<T> dynamic_pointer_cast(ref<Y> r SCAPIX_JNI_LIFETIMEBOUND)
{
	return ref<>(r)->template instance_of<T>();
}

template <typename T, typename Y, scope Scope>
inline ref<T> dynamic_pointer_cast(const owned_ref<Y, Scope>& r SCAPIX_JNI_LIFETIMEBOUND)
{
	return ref<>(r)->template instance_of<T>();
}

template <typename T, typename Y, scope Scope>
inline owned_ref<T, Scope> dynamic_pointer_cast(owned_ref<Y, Scope>&& r)
{
	if (ref<>(r)->template is_instance_of<T>())
		return static_pointer_cast<T>(std::move(r));

	return nullptr;
}

} // namespace scapix::jni

#endif // SCAPIX_JNI_CAST_H
