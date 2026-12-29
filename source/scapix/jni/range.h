/*
	scapix/jni/range.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_RANGE_H
#define SCAPIX_JNI_RANGE_H

#include <cstddef>
#include <iterator>
#include <type_traits>
#include <utility>
#include <scapix/jni/object.h>
#include <scapix/jni/ref.h>
#include <scapix/jni/cast.h>
#include <scapix/jni/generics.h>

namespace scapix::jni {

/*

C++ input range over java.lang.Iterable (any java.util.Collection) or java.util.Iterator:

	for (ref<string> s : jni::range<string>(list))
		...

	for (std::string s : jni::range<string>(list)) // converted
		...

Java type must be known statically: object type must be (or declare as base class)
java.lang.Iterable or java.util.Iterator. For raw types (like object<"java/util/ArrayList">),
declare base class, or use static_pointer_cast<java_lang_iterable>().

Element type E defaults to the first type argument of a generic type (its upper bound), otherwise object<>.
Elements are cast to E without a check (Java generics are erased).

Dereferencing the iterator returns ref<E>, valid until the iterator is incremented:
use its new_local() or new_global() to keep the element longer.
Only one local reference to an element is alive at a time, regardless of collection size.

Range owns Iterable or Iterator when it is moved to jni::range() (or temporary), otherwise borrows it.

null Iterable or Iterator is an empty range.

*/

using java_lang_iterable = object<"java/lang/Iterable">;
using java_util_iterator = object<"java/util/Iterator">;

// Ref: ref (borrowed), local_ref or global_ref (owned).

template <object_type E = object<>, ref_type Ref = ref<java_lang_iterable>>
class iterable_range;

template <object_type E = object<>, ref_type Ref = ref<java_util_iterator>>
class iterator_range;

template <object_type E = object<>>
class range_iterator
{
public:

	using value_type = ref<E>;
	using reference = ref<E>;
	using difference_type = std::ptrdiff_t;
	using iterator_concept = std::input_iterator_tag;

	range_iterator() = default;

	range_iterator(range_iterator&&) = default;
	range_iterator& operator = (range_iterator&&) = default;

	reference operator * () const noexcept { return current; } // not SCAPIX_JNI_LIFETIMEBOUND: MSVC /analyze false positive in range-for (C26815)

	range_iterator& operator ++ ()
	{
		advance();
		return *this;
	}

	void operator ++ (int)
	{
		advance();
	}

	friend bool operator == (const range_iterator& i, std::default_sentinel_t) noexcept
	{
		return !i.iterator;
	}

private:

	template <object_type, ref_type>
	friend class iterable_range;

	template <object_type, ref_type>
	friend class iterator_range;

	explicit range_iterator(local_ref<java_util_iterator>&& i) : iterator(std::move(i))
	{
		if (iterator)
			advance();
	}

	void advance()
	{
		if (iterator->call_method<"hasNext", jboolean()>())
			current = static_pointer_cast<E>(iterator->call_method<"next", object<>()>());
		else
			*this = range_iterator(); // end
	}

	local_ref<java_util_iterator> iterator;
	local_ref<E> current;

};

// Range over java.lang.Iterable: each begin() creates new Java iterator.

template <object_type E, ref_type Ref>
class iterable_range
{
public:

	using iterator = range_iterator<E>;

	explicit iterable_range(Ref iterable) : iterable(std::move(iterable)) {}

	iterator begin() const
	{
		return iterator(iterable ? iterable->template call_method<"iterator", java_util_iterator()>() : nullptr);
	}

	std::default_sentinel_t end() const noexcept { return {}; }

private:

	Ref iterable;

};

// Range over java.util.Iterator: single pass, begin() may only be called once.

template <object_type E, ref_type Ref>
class iterator_range
{
public:

	using iterator = range_iterator<E>;

	explicit iterator_range(Ref iterator) : source(std::move(iterator)) {}

	iterator begin()
	{
		return iterator(source.new_local());
	}

	std::default_sentinel_t end() const noexcept { return {}; }

private:

	Ref source;

};

namespace detail {

template <typename Args> struct range_element { using type = object<>; };
template <typename E, typename ...Args> struct range_element<std::tuple<E, Args...>> { using type = upper_t<E>; };

template <typename E, typename R>
using range_element_t = std::conditional_t<std::is_void_v<E>, typename range_element<type_arguments_t<java_t<std::remove_cvref_t<R>>>>::type, E>;

template <typename R, typename J>
concept ref_to = ref_type<std::remove_cvref_t<R>> && object_convertible_to<typename std::remove_cvref_t<R>::element_type, J>;

} // namespace detail

// E = void: deduce element type, see above.
// r is taken over when moved (temporary), otherwise borrowed.
// If object is both Iterable and Iterator, it is iterated as Iterable.

template <typename E = void, detail::ref_to<java_lang_iterable> R>
auto range(R&& r)
{
	auto iterable = static_pointer_cast<java_lang_iterable>(std::forward<R>(r));
	return iterable_range<detail::range_element_t<E, R>, decltype(iterable)>(std::move(iterable));
}

template <typename E = void, detail::ref_to<java_util_iterator> R>
	requires (!detail::ref_to<R, java_lang_iterable>)
auto range(R&& r)
{
	auto iterator = static_pointer_cast<java_util_iterator>(std::forward<R>(r));
	return iterator_range<detail::range_element_t<E, R>, decltype(iterator)>(std::move(iterator));
}

} // namespace scapix::jni

#endif // SCAPIX_JNI_RANGE_H
