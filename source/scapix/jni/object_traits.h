/*
	scapix/jni/object_traits.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_OBJECT_TRAITS_H
#define SCAPIX_JNI_OBJECT_TRAITS_H

namespace scapix::java_api {

// Generated code specializes java_api::object_traits,
// where names of generated classes do not need to be qualified.
// Otherwise, uses traits from (complete) object type.

template <typename T>
struct object_traits {};

template <typename T>
	requires requires { T::class_name; typename T::base_classes; }
struct object_traits<T>
{
	static constexpr auto class_name = T::class_name;
	using base_classes = typename T::base_classes;
};

} // namespace scapix::java_api

namespace scapix::jni {

// object_traits
// Specialized to provide traits for incomplete object type.
// Otherwise, uses java_api::object_traits.
//
// A specialization for a generic class can also check bounds of its type arguments:
//
// Java: class EnumSet<E extends Enum<E>>
// C++:  static constexpr void bounds() { static_assert(bounded_by<E, Enum<E>>); }
//
// bounds() is called by ref<T>, for T and for every type argument of T.

template <typename T>
struct object_traits : java_api::object_traits<T> {};

// object_type

template <typename T>
concept object_type = requires { object_traits<T>::class_name; };

template <object_type T>
constexpr auto class_name_v = object_traits<T>::class_name;

template <object_type T>
using base_classes_t = typename object_traits<T>::base_classes;

// same_class_as
// Same Java class, regardless of C++ type (for example, object<"java/util/HashMap"> and generated java::util::HashMap).

template <typename T1, typename T2>
concept same_class_as = object_type<T1> && object_type<T2> && class_name_v<T1> == class_name_v<T2>;

} // namespace scapix::jni

#endif // SCAPIX_JNI_OBJECT_TRAITS_H
