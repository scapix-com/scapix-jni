/*
	scapix/jni/fwd/convert.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_FWD_CONVERT_H
#define SCAPIX_JNI_FWD_CONVERT_H

#include <type_traits>
#include <utility>
#include <scapix/jni/type_traits.h>
#include <scapix/jni/fwd/ref.h>

namespace scapix::jni {

// Conversion between values of Java type J and C++ type Cpp, for example convert<string, std::string>.
//
// Specializations: static Cpp cpp(ref<J>), static ref<J> jni(Cpp), or only one of them (for primitives, J instead of ref<J>).
// cpp() is never called with null reference: convert_cpp() returns Cpp() instead.

template <typename J, typename Cpp>
struct convert;

// convert specialization for (possibly erased) J and (possibly cv/ref qualified) Cpp

template <typename J, typename Cpp>
using convert_t = convert<remove_erased_t<J>, std::remove_cvref_t<Cpp>>;

// convert_jni<J>(cpp): J is Java type, returns its JNI value type (ref<J> or primitive).
// convert_cpp<Cpp>(jni): Cpp is C++ type to return, including ref of any scope.
//
// ref to ref (same class, base class, or other scope) is not converted: the same reference is passed.

template <java_type J, typename Cpp>
value_t<J> convert_jni(Cpp&& cpp)
{
	if constexpr (object_type<J> && ref_type<std::remove_cvref_t<Cpp>>)
		return value_t<J>(std::forward<Cpp>(cpp));
	else
		return convert_t<J, Cpp>::jni(std::forward<Cpp>(cpp));
}

template <typename Cpp, typename Jni>
	requires param_type<std::remove_cvref_t<Jni>>
std::remove_cvref_t<Cpp> convert_cpp(Jni&& jni)
{
	if constexpr (ref_type<std::remove_cvref_t<Jni>> && ref_type<std::remove_cvref_t<Cpp>>)
	{
		return std::forward<Jni>(jni);
	}
	else
	{
		// null check only for references: for primitives it is a wasted branch, and loses the sign of -0.0

		if constexpr (ref_type<std::remove_cvref_t<Jni>>)
			if (!jni)
				return {};

		return convert_t<java_t<std::remove_cvref_t<Jni>>, Cpp>::cpp(std::forward<Jni>(jni));
	}
}

} // namespace scapix::jni

#endif // SCAPIX_JNI_FWD_CONVERT_H
