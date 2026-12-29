/*
	scapix/jni/fwd/array.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_FWD_ARRAY_H
#define SCAPIX_JNI_FWD_ARRAY_H

#include <tuple>
#include <scapix/jni/object_traits.h>
#include <scapix/jni/fwd/object.h>
#include <scapix/jni/fwd/signature.h>

namespace scapix::jni {

template <typename T>
class array;

template <typename T>
struct object_traits<array<T>>
{
	static constexpr auto class_name = "[" + signature_v<T>;
	using base_classes = std::tuple<object<>>;
};

// Object arrays are covariant: array<Integer> -> array<Number> -> array<Object> -> Object

namespace detail {

template <typename T, typename Bases> struct array_base_classes { using type = std::tuple<T>; };
template <typename T, typename B, typename ...Bases> struct array_base_classes<T, std::tuple<B, Bases...>> { using type = std::tuple<array<B>, array<Bases>...>; };

} // namespace detail

template <object_type T>
struct object_traits<array<T>>
{
	static constexpr auto class_name = "[" + signature_v<T>;
	using base_classes = typename detail::array_base_classes<T, base_classes_t<T>>::type;
};

} // namespace scapix::jni

#endif // SCAPIX_JNI_FWD_ARRAY_H
