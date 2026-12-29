/*
	scapix/jni/fwd/ref.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_FWD_REF_H
#define SCAPIX_JNI_FWD_REF_H

#include <scapix/jni/detail/api/ref.h>
#include <scapix/jni/fwd/object.h>

namespace scapix::jni {

using scope = detail::api::scope;

template <typename T = object<>>
class ref;

template <typename T, scope Scope>
class owned_ref;

template <typename T = object<>>
using local_ref = owned_ref<T, scope::local>;

template <typename T = object<>>
using global_ref = owned_ref<T, scope::global>;

template <typename T = object<>>
class weak_ref;

namespace detail {

template <typename T>
constexpr bool is_ref = false;

template <typename T>
constexpr bool is_ref<ref<T>> = true;

template <typename T>
constexpr bool is_owned_ref = false;

template <typename T, scope Scope>
constexpr bool is_owned_ref<owned_ref<T, Scope>> = true;

} // namespace detail

// local_ref, global_ref

template <typename T>
concept owned_ref_type = detail::is_owned_ref<T>;

// ref, local_ref, global_ref (not weak_ref: it must be locked to be used)

template <typename T>
concept ref_type = detail::is_ref<T> || owned_ref_type<T>;

} // namespace scapix::jni

#endif // SCAPIX_JNI_FWD_REF_H
