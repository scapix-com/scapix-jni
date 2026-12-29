/*
	scapix/jni/compare.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_COMPARE_H
#define SCAPIX_JNI_COMPARE_H

#include <cstddef>
#include <functional>
#include <scapix/jni/ref.h>
#include <scapix/jni/type_traits.h>
#include <scapix/jni/object.h>

namespace scapix::jni {

// All function objects accept ref, local_ref and global_ref (transparent: any of them can be used to find a key of the other type).

// Identity (reference) equality:
// JNI IsSameObject()

template <object_type T>
struct ref_identity_equal
{
	using is_transparent = void;

	template <object_convertible_to<T> Y1, object_convertible_to<T> Y2>
	bool operator()(ref<Y1> r1, ref<Y2> r2) const
	{
		return r1 == r2;
	}
};

// Identity (reference) hash:
// java.lang.System.identityHashCode()
// non-virtual Object.hashCode()

template <object_type T>
struct ref_identity_hash
{
	using is_transparent = void;

	template <object_convertible_to<T> Y>
	std::size_t operator()(ref<Y> r) const
	{
		return object<"java/lang/System">::call_static_method<"identityHashCode", jint(object<>)>(r);
	}
};

// Value (content) equality:
// java.lang.Object.equals()
// java.util.Objects.equals()

template <object_type T>
struct ref_value_equal
{
	using is_transparent = void;

	template <object_convertible_to<T> Y1, object_convertible_to<T> Y2>
	bool operator()(ref<Y1> r1, ref<Y2> r2) const
	{
		return object<"java/util/Objects">::call_static_method<"equals", jboolean(object<>, object<>)>(r1, r2);
	}
};

// Value (content) hash:
// java.lang.Object.hashCode()
// java.util.Objects.hashCode()

template <object_type T>
struct ref_value_hash
{
	using is_transparent = void;

	template <object_convertible_to<T> Y>
	std::size_t operator()(ref<Y> r) const
	{
		//return object<"java/util/Objects">::call_static_method<"hashCode", jint(object<>)>(r);

		if (!r)
			return 0;

		return ref<>(r)->call_method<"hashCode", jint()>();
	}
};

// ref_less
// java.lang.Comparable.compareTo()

template <object_convertible_to<object<"java/lang/Comparable">> T>
struct ref_less
{
	using is_transparent = void;

	template <object_convertible_to<T> Y1, object_convertible_to<T> Y2>
	bool operator()(ref<Y1> r1, ref<Y2> r2) const
	{
		// null ref is less than non-null ref.

		if (!r2)
			return false;

		if (!r1)
			return true;

		return ref<object<"java/lang/Comparable">>(r1)->call_method<"compareTo", jint(object<>)>(r2) < 0;
	}
};

} // namespace scapix::jni

// Specializations of std::equal_to and std::hash.
//
// By default, references use identity (reference) equality and hash:
// std::unordered_map<jni::global_ref<JavaClass>, value_type> map;
//
// You can also specify value (content) equality and hash:
// std::unordered_map<jni::global_ref<JavaClass>, value_type, jni::ref_value_hash<JavaClass>, jni::ref_value_equal<JavaClass>> map;

template <scapix::jni::ref_type Ref>
struct std::equal_to<Ref> : scapix::jni::ref_identity_equal<scapix::jni::java_t<Ref>> {};

template <scapix::jni::ref_type Ref>
struct std::hash<Ref> : scapix::jni::ref_identity_hash<scapix::jni::java_t<Ref>> {};

// Specialization of std::less.
//
// Only for classes implementing java.lang.Comparable:
// std::map<jni::global_ref<JavaClass>, value_type> map;

template <scapix::jni::ref_type Ref>
	requires scapix::jni::object_convertible_to<scapix::jni::java_t<Ref>, scapix::jni::object<"java/lang/Comparable">>
struct std::less<Ref> : scapix::jni::ref_less<scapix::jni::java_t<Ref>> {};

#endif // SCAPIX_JNI_COMPARE_H
