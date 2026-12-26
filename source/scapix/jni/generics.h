/*
	scapix/jni/generics.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_GENERICS_H
#define SCAPIX_JNI_GENERICS_H

#include <scapix/jni/element.h>
#include <scapix/jni/fwd/object.h>
#include <scapix/jni/fwd/signature.h>

// Specializations of traits (element_type, signature) for these types are declared here, with the types.
// A specialization must be visible before its first use, otherwise primary template is silently used instead.
// Any header which declares these types (including forward declarations) must also declare their specializations.

namespace scapix::jni {

// parameterized
//
// Parameterized type (like Java Map<String, Integer>) when not using generated headers.
//
// With generated headers: ref<java::util::Set<java::lang::String>>
// Without generated headers: ref<parameterized<java_util_set, object<"java/lang/String">>>
//
// T is a raw (non-generic) reference type, which provides class name and base classes.

template <typename T, typename ...Args>
class parameterized;

template <typename T, typename ...Args>
struct element_type<parameterized<T, Args...>>
{
	using type = T;
};

// erased
//
// Type T with JNI signature of Erasure.
//
// Java erases type variables to the erasure of their first bound (java.lang.Object, if not bounded):
// the signature of "E get(int)" in List<E> is "(I)Ljava/lang/Object;", for any E.
// Erasure is a raw type: E in Enum<E extends Enum<E>> is erased to raw Enum, not Enum<E>.
//
// Used only in signatures: values are ref<T> and local_ref<T>, not ref<erased<T>>.
//
// local_ref<java::lang::String> s = list->call_method<"get", erased<java::lang::String>(jint)>(0);

template <typename T, typename Erasure = object<>>
class erased;

template <typename T, typename Erasure>
struct element_type<erased<T, Erasure>>
{
	using type = element_type_t<T>;
};

template <typename T, typename Erasure>
struct signature<erased<T, Erasure>>
{
	static constexpr auto value = signature_v<Erasure>;
};

} // namespace scapix::jni

#endif // SCAPIX_JNI_GENERICS_H
