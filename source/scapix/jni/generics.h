/*
	scapix/jni/generics.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_GENERICS_H
#define SCAPIX_JNI_GENERICS_H

#include <concepts>
#include <tuple>
#include <type_traits>
#include <scapix/jni/object_traits.h>
#include <scapix/jni/fwd/array.h>
#include <scapix/jni/fwd/object.h>

/*

Generic types

Java                      C++

List<String>              java::util::List<java::lang::String>, or without generated headers:
                          parameterized<object<"java/util/List">, string>
List<? extends Number>    List<extends<Number>>
List<? super Integer>     List<super<Integer>>
List<?>                   List<unbounded>
E get(int)                erased<E>(jint), only in signatures: values are ref<E>

Type arguments of generic methods are specified explicitly:

// Java: <T> void copy(List<? super T> dest, List<? extends T> src)
template <object_type T> void copy(ref<List<super<T>>> dest, ref<List<extends<T>>> src);

copy<Integer>(numbers, integers);

They are not deduced from wildcards (List<Integer> only converts to List<extends<Integer>>) and from base classes
(ArrayList<Integer> only converts to List<Integer>).

*/

namespace scapix::jni {

template <typename T>
class extends;

template <typename T>
class super;

using unbounded = extends<object<>>;

// T: raw type. Its base classes are also raw, so conversions to parameterized base classes are not checked.

template <typename T, typename ...Args>
class parameterized;

// Java erases type variable to the erasure of its first bound: a raw type, java.lang.Object if not bounded.

template <typename T, typename Erasure = object<>>
class erased;

// Wildcard and parameterized types have class name and bounds() of the class they refer to, and are derived from it.

template <typename T>
struct object_traits<extends<T>> : object_traits<T> { using base_classes = std::tuple<T>; };

template <typename T>
struct object_traits<super<T>> : object_traits<unbounded> {};

template <typename T, typename ...Args>
struct object_traits<parameterized<T, Args...>> : object_traits<extends<T>> {};

template <typename T, typename Erasure>
struct object_traits<erased<T, Erasure>> : object_traits<Erasure> {};

namespace detail {

// upper_t, lower_t
//
// Value of type argument A converts to upper_t<A>, and lower_t<A> converts to it:
//
// A           upper_t<A>  lower_t<A>
//
// T           T           T
// extends<T>  T           extends<T> (only null converts to it)
// super<T>    object<>    T

template <typename A> struct argument_bounds { using upper = A; using lower = A; };
template <typename T> struct argument_bounds<extends<T>> : argument_bounds<T> { using lower = extends<T>; };
template <typename T> struct argument_bounds<super<T>> : argument_bounds<T> { using upper = object<>; };

template <typename A>
using upper_t = typename argument_bounds<A>::upper;

template <typename A>
using lower_t = typename argument_bounds<A>::lower;

template <typename T> struct remove_erased { using type = T; };
template <typename T, typename Erasure> struct remove_erased<erased<T, Erasure>> { using type = T; };
template <typename T> struct remove_erased<array<T>> { using type = array<typename remove_erased<T>::type>; };

template <typename T> struct remove_arguments { using type = T; };
template <typename T, typename ...Args> struct remove_arguments<parameterized<T, Args...>> { using type = T; };

// Raw type has no type arguments. Element type of array can be primitive: extends<T> is always a class.

template <typename T> struct type_arguments { using type = std::tuple<>; };
template <template <typename...> class Class, typename ...Args> struct type_arguments<Class<Args...>> { using type = std::tuple<Args...>; };
template <typename T, typename ...Args> struct type_arguments<parameterized<T, Args...>> { using type = std::tuple<Args...>; };
template <typename T> struct type_arguments<extends<T>> : type_arguments<T> {};
template <typename T> struct type_arguments<array<T>> { using type = std::tuple<extends<T>>; };

template <typename T>
using type_arguments_t = typename type_arguments<T>::type;

} // namespace detail

// erased<T>, array<erased<T>> -> T, array<T>

template <typename T>
using remove_erased_t = typename detail::remove_erased<T>::type;

// Class whose members are called by ref<T>.

template <typename T>
using element_type_t = typename detail::remove_arguments<detail::upper_t<T>>::type;

/*

object_convertible_to

ref<From> converts to ref<To> when From is a subclass of To, and type arguments of To contain type arguments of From:
extends<T> contains subclasses of T, super<T> contains superclasses of T, T contains only itself.
Raw types convert to and from any type arguments, like in Java.

*/

namespace detail {

template <typename From, typename To>
consteval bool converts();

template <typename Arg, typename From>
constexpr bool contains = converts<From, Arg>() && converts<Arg, From>();

template <typename T, typename From>
constexpr bool contains<extends<T>, From> = converts<From, T>();

template <typename T, typename From>
constexpr bool contains<super<T>, From> = converts<T, From>();

template <typename Args, typename From>
constexpr bool contains_all = true; // one of the types is raw

template <typename ...Args, typename ...From>
	requires (sizeof...(Args) == sizeof...(From))
constexpr bool contains_all<std::tuple<Args...>, std::tuple<From...>> = (contains<Args, From> && ...);

template <typename From, typename To>
constexpr bool any_converts = false;

template <typename ...From, typename To>
constexpr bool any_converts<std::tuple<From...>, To> = (converts<From, To>() || ...);

template <typename From, typename To>
constexpr bool is_subclass = any_converts<base_classes_t<From>, To>;

template <typename From, same_class_as<From> To>
constexpr bool is_subclass<From, To> = contains_all<type_arguments_t<To>, type_arguments_t<From>>;

template <object_type From, object_type To>
constexpr bool is_subclass<array<From>, array<To>> = converts<From, To>();

template <typename From, typename T>
constexpr bool is_subclass<From, extends<T>> = false;

template <typename From, typename To>
consteval bool converts()
{
	if constexpr (std::same_as<From, To>)
		return true;
	else
		return is_subclass<upper_t<From>, lower_t<To>>;
}

} // namespace detail

template <typename From, typename To>
concept object_convertible_to = object_type<From> && object_type<To> && detail::converts<From, To>();

// bounded_by
//
// Java: <T extends Bound1 & Bound2>
// C++:  template <object_type T> requires bounded_by<T, Bound1, Bound2>
//
// Wildcards are not checked.

namespace detail {

template <typename T>
concept wildcard = !std::same_as<T, upper_t<T>>;

} // namespace detail

template <typename T, typename ...Bounds>
concept bounded_by = object_type<T> && ((detail::wildcard<T> || detail::wildcard<Bounds> || detail::converts<T, Bounds>()) && ...);

// check_bounds: calls object_traits::bounds() for T and its type arguments, which can't be primitives.

namespace detail {

template <typename T>
consteval bool check_bounds();

template <typename Args>
constexpr bool check_arguments = false;

template <typename ...Args>
constexpr bool check_arguments<std::tuple<Args...>> = ((std::is_class_v<Args> && check_bounds<Args>()) && ...);

template <typename T>
consteval bool check_bounds()
{
	if constexpr (requires { object_traits<T>::bounds(); })
		object_traits<T>::bounds();

	return check_arguments<type_arguments_t<T>>;
}

} // namespace detail

} // namespace scapix::jni

#endif // SCAPIX_JNI_GENERICS_H
