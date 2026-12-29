#include <concepts>
#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>
#include <scapix/jni/type_traits.h>
#include <scapix/jni/object.h>
#include <scapix/jni/array.h>
#include <scapix/jni/string.h>
#include <scapix/jni/ref.h>
#include <scapix/jni/convert.h>
#include "test_generics.h"

namespace jni = scapix::jni;

using jni::object;
using jni::array;
using jni::erased;
using jni::extends;
using jni::super;
using jni::unbounded;
using jni::parameterized;
using jni::detail::upper_t;
using jni::detail::lower_t;

using namespace test_generics;

namespace {

using O = object<>;
using N = object<"java/lang/Number">;
using I = object<"java/lang/Integer", N>;
using S = jni::string;

// Raw types, as used with parameterized.

using raw_list = object<"java/util/List">;
using raw_array_list = object<"java/util/ArrayList", raw_list>;

template <typename From, typename To>
constexpr bool cv = jni::object_convertible_to<From, To>;

// object_type, class_name_v, handle_type_t

static_assert(jni::object_type<List<I>>);
static_assert(jni::object_type<extends<I>>);
static_assert(jni::object_type<super<I>>);
static_assert(jni::object_type<unbounded>);
static_assert(jni::object_type<erased<I>>);
static_assert(jni::object_type<parameterized<raw_list, I>>);

static_assert(jni::class_name_v<List<I>> == "java/util/List");
static_assert(jni::class_name_v<extends<I>> == "java/lang/Integer");
static_assert(jni::class_name_v<super<I>> == "java/lang/Object");
static_assert(jni::class_name_v<parameterized<raw_list, I>> == "java/util/List");

static_assert(std::is_same_v<jni::handle_type_t<List<S>>, jobject>);
static_assert(std::is_same_v<jni::handle_type_t<extends<S>>, jstring>);
static_assert(std::is_same_v<jni::handle_type_t<super<S>>, jobject>);
static_assert(std::is_same_v<jni::handle_type_t<erased<S>>, jobject>);
static_assert(std::is_same_v<jni::handle_type_t<erased<I, S>>, jstring>);
static_assert(std::is_same_v<jni::handle_type_t<array<List<S>>>, jobjectArray>);

// Class hierarchy

static_assert(cv<I, N>);
static_assert(cv<I, O>);
static_assert(!cv<N, I>);
static_assert(!cv<S, N>);
static_assert(!cv<jint, O>);
static_assert(!cv<O, jint>);

// Type arguments: same type

static_assert(cv<List<I>, List<I>>);
static_assert(!cv<List<I>, List<N>>);
static_assert(!cv<List<N>, List<I>>);
static_assert(cv<ArrayList<I>, List<I>>);
static_assert(cv<ArrayList<I>, Collection<I>>);
static_assert(!cv<ArrayList<I>, List<N>>);
static_assert(cv<ArrayList<I>, O>);
static_assert(!cv<List<I>, ArrayList<I>>);
static_assert(cv<Map<S, I>, Map<S, I>>);
static_assert(!cv<Map<S, I>, Map<I, I>>);

// Type arguments: extends

static_assert(cv<List<I>, List<extends<N>>>);
static_assert(!cv<List<N>, List<extends<I>>>);
static_assert(cv<List<extends<I>>, List<extends<N>>>);
static_assert(!cv<List<extends<N>>, List<extends<I>>>);
static_assert(!cv<List<extends<N>>, List<N>>);
static_assert(cv<ArrayList<I>, Collection<extends<N>>>);
static_assert(cv<Map<S, I>, Map<S, extends<N>>>);

// Type arguments: super

static_assert(cv<List<N>, List<super<I>>>);
static_assert(!cv<List<I>, List<super<N>>>);
static_assert(cv<List<super<N>>, List<super<I>>>);
static_assert(!cv<List<super<I>>, List<super<N>>>);
static_assert(!cv<List<super<N>>, List<N>>);
static_assert(!cv<List<super<I>>, List<extends<N>>>);
static_assert(!cv<List<extends<N>>, List<super<N>>>);

// ? super Object can only be Object (javac rejects this conversion).

static_assert(cv<List<super<O>>, List<O>>);

// Type arguments: wildcard of a wildcard, like Collection<? extends E> parameter of List<E> when E is a wildcard.

static_assert(cv<List<extends<N>>, Collection<extends<extends<N>>>>);
static_assert(!cv<List<I>, Collection<extends<extends<N>>>>);
static_assert(cv<List<I>, Collection<extends<super<I>>>>);
static_assert(!cv<List<N>, Collection<extends<super<I>>>>);
static_assert(cv<List<O>, Collection<super<extends<N>>>> && cv<List<N>, Collection<super<extends<N>>>>);
static_assert(cv<List<List<I>>, Collection<super<extends<List<I>>>>>);
static_assert(!cv<List<I>, Collection<super<extends<N>>>>);

// Type arguments: unbounded

static_assert(cv<List<I>, List<unbounded>>);
static_assert(cv<List<extends<N>>, List<unbounded>>);
static_assert(cv<List<super<N>>, List<unbounded>>);
static_assert(!cv<List<unbounded>, List<O>>);

// Raw types convert to and from any parameterization.

static_assert(cv<raw_list, List<I>>);
static_assert(cv<List<I>, raw_list>);
static_assert(cv<ArrayList<I>, raw_list>);
static_assert(cv<raw_list, parameterized<raw_list, I>>);
static_assert(cv<parameterized<raw_list, I>, raw_list>);

// parameterized: type arguments are compared, also with generated types.

static_assert(cv<parameterized<raw_list, I>, parameterized<raw_list, I>>);
static_assert(!cv<parameterized<raw_list, I>, parameterized<raw_list, N>>);
static_assert(cv<parameterized<raw_list, I>, parameterized<raw_list, extends<N>>>);
static_assert(cv<parameterized<raw_list, I>, List<I>>);
static_assert(cv<List<I>, parameterized<raw_list, I>>);
static_assert(!cv<parameterized<raw_list, I>, List<N>>);
static_assert(!cv<List<I>, parameterized<raw_list, N>>);
static_assert(cv<List<I>, parameterized<raw_list, extends<N>>>);
static_assert(cv<parameterized<raw_list, I>, List<extends<N>>>);
static_assert(cv<ArrayList<I>, parameterized<raw_list, I>>);
static_assert(!cv<ArrayList<I>, parameterized<raw_list, N>>);

// Base classes of parameterized are raw, so conversion to a parameterized base class is unchecked.

static_assert(cv<parameterized<raw_array_list, I>, parameterized<raw_list, N>>);
static_assert(cv<parameterized<raw_array_list, I>, List<N>>);

// Wildcard values

static_assert(cv<extends<I>, N>);
static_assert(!cv<extends<N>, I>);
static_assert(cv<super<I>, O>);
static_assert(!cv<super<I>, N>);
static_assert(cv<I, super<N>>);
static_assert(!cv<N, super<I>>);
static_assert(!cv<I, extends<N>>);
static_assert(cv<extends<N>, extends<N>>);

// Arrays

static_assert(cv<array<I>, array<N>>);
static_assert(!cv<array<N>, array<I>>);
static_assert(cv<array<I>, array<O>>);
static_assert(cv<array<array<I>>, array<array<N>>>);
static_assert(cv<array<List<I>>, array<List<extends<N>>>>);
static_assert(!cv<array<List<I>>, array<List<N>>>);
static_assert(cv<array<jint>, array<jint>>);
static_assert(!cv<array<jint>, array<jlong>>);
static_assert(cv<array<jint>, O>);
static_assert(cv<array<extends<I>>, array<N>> && !cv<array<I>, array<extends<I>>>);
static_assert(cv<array<I>, array<super<I>>> && !cv<array<N>, array<super<I>>>);
static_assert(cv<extends<array<List<I>>>, array<List<extends<N>>>>);

// ref conversions

static_assert(std::is_convertible_v<jni::ref<ArrayList<I>>, jni::ref<List<I>>>);
static_assert(std::is_convertible_v<jni::ref<List<I>>, jni::ref<List<extends<N>>>>);
static_assert(std::is_convertible_v<jni::ref<List<N>>, jni::ref<Collection<super<I>>>>);
static_assert(!std::is_convertible_v<jni::ref<ArrayList<I>>, jni::ref<List<N>>>);
static_assert(!std::is_convertible_v<jni::ref<List<I>>, jni::ref<ArrayList<I>>>);
static_assert(std::is_convertible_v<jni::ref<extends<I>>, jni::ref<N>>);
static_assert(std::is_convertible_v<jni::ref<I>, jni::ref<super<N>>>);
static_assert(!std::is_convertible_v<jni::ref<I>, jni::ref<extends<N>>>);

// base_classes_t

template <typename T, typename ...Bases>
constexpr bool has_base_classes = std::is_same_v<jni::base_classes_t<T>, std::tuple<Bases...>>;

static_assert(has_base_classes<ArrayList<S>, List<S>>);
static_assert(has_base_classes<parameterized<raw_array_list, I>, raw_array_list>);
static_assert(has_base_classes<extends<I>, I>);
static_assert(has_base_classes<super<I>, O>);
static_assert(has_base_classes<unbounded, O>);
static_assert(has_base_classes<O>);
static_assert(has_base_classes<array<I>, array<N>>);
static_assert(has_base_classes<array<O>, O>);
static_assert(has_base_classes<array<parameterized<raw_list, I>>, array<raw_list>>);
static_assert(has_base_classes<array<extends<I>>, array<I>>);
static_assert(has_base_classes<array<super<I>>, array<O>>);
static_assert(has_base_classes<array<unbounded>, array<O>>);

// Every base class is also a conversion.

static_assert(cv<parameterized<raw_array_list, I>, raw_array_list>);
static_assert(cv<parameterized<raw_array_list, I>, raw_list>);
static_assert(cv<array<parameterized<raw_array_list, I>>, array<raw_list>>);
static_assert(cv<array<extends<I>>, array<I>>);
static_assert(cv<array<super<I>>, array<O>>);
static_assert(cv<array<unbounded>, array<O>>);
static_assert(cv<array<unbounded>, O>);

// upper_t, lower_t

static_assert(std::is_same_v<upper_t<I>, I> && std::is_same_v<lower_t<I>, I>);
static_assert(std::is_same_v<upper_t<extends<I>>, I> && std::is_same_v<lower_t<extends<I>>, extends<I>>);
static_assert(std::is_same_v<upper_t<super<I>>, O> && std::is_same_v<lower_t<super<I>>, I>);
static_assert(std::is_same_v<upper_t<unbounded>, O> && std::is_same_v<lower_t<unbounded>, unbounded>);
static_assert(std::is_same_v<upper_t<List<extends<I>>>, List<extends<I>>>); // only wildcard itself
static_assert(std::is_same_v<upper_t<extends<List<extends<I>>>>, List<extends<I>>>);
static_assert(std::is_same_v<upper_t<extends<extends<I>>>, I> && std::is_same_v<lower_t<super<super<I>>>, I>);

// Generic methods, declared like generated bindings: type arguments are specified explicitly.

struct methods
{
	// Java: <T> List<T> unmodifiableList(List<? extends T> list)

	template <jni::object_type T>
	static jni::local_ref<List<T>> unmodifiable_list(jni::ref<List<extends<T>>>);

	// Java: <T> void fill(List<? super T> list, T obj)

	template <jni::object_type T>
	static void fill(jni::ref<List<super<T>>>, jni::ref<T>);

	// Java: <T> void copy(List<? super T> dest, List<? extends T> src)

	template <jni::object_type T>
	static void copy(jni::ref<List<super<T>>>, jni::ref<List<extends<T>>>);

	// Java: <T extends Number> void sort(List<T> list)

	template <jni::object_type T>
		requires jni::bounded_by<T, N>
	static void sort(jni::ref<List<T>>);

	// Java: <K, V> Map<K, V> copyOf(Map<? extends K, ? extends V> map)

	template <jni::object_type K, jni::object_type V>
	static jni::local_ref<Map<K, V>> copy_of(jni::ref<Map<extends<K>, extends<V>>>);
};

template <typename T, typename Arg>
constexpr bool unmodifiable_list = requires (Arg arg) { { methods::unmodifiable_list<T>(std::move(arg)) } -> std::same_as<jni::local_ref<List<T>>>; };

template <typename T, typename Dest, typename Arg>
constexpr bool fill = requires (Dest dest, Arg arg) { methods::fill<T>(std::move(dest), std::move(arg)); };

template <typename T, typename Dest, typename Src>
constexpr bool copy = requires (Dest dest, Src src) { methods::copy<T>(std::move(dest), std::move(src)); };

template <typename T, typename Arg>
constexpr bool sort = requires (Arg arg) { methods::sort<T>(std::move(arg)); };

template <typename K, typename V, typename Arg>
constexpr bool copy_of = requires (Arg arg) { { methods::copy_of<K, V>(std::move(arg)) } -> std::same_as<jni::local_ref<Map<K, V>>>; };

static_assert(unmodifiable_list<I, jni::ref<List<I>>> && unmodifiable_list<N, jni::ref<List<I>>>);
static_assert(unmodifiable_list<N, jni::local_ref<ArrayList<extends<I>>>> && unmodifiable_list<I, jni::ref<raw_list>>);
static_assert(!unmodifiable_list<I, jni::ref<List<N>>>);

static_assert(fill<I, jni::ref<List<N>>, jni::ref<I>> && fill<I, jni::local_ref<ArrayList<super<I>>>, jni::local_ref<I>>);
static_assert(fill<S, jni::ref<ArrayList<S>>, const char*> && fill<S, jni::ref<ArrayList<S>>, std::nullptr_t>);
static_assert(!fill<I, jni::ref<List<I>>, jni::ref<N>> && !fill<I, jni::ref<List<extends<N>>>, jni::ref<I>>);

static_assert(copy<I, jni::ref<List<N>>, jni::ref<ArrayList<I>>> && copy<I, jni::ref<List<super<N>>>, jni::ref<List<extends<I>>>>);
static_assert(!copy<N, jni::ref<List<I>>, jni::ref<List<N>>> && !copy<I, jni::ref<List<I>>, jni::ref<List<N>>>);

static_assert(sort<I, jni::ref<ArrayList<I>>> && !sort<S, jni::ref<ArrayList<S>>>);
static_assert(copy_of<S, N, jni::ref<TreeMap<S, I>>> && !copy_of<S, S, jni::ref<TreeMap<S, I>>>);

// bounded_by

static_assert(jni::bounded_by<I, N>);
static_assert(!jni::bounded_by<N, I>);
static_assert(jni::bounded_by<I, N, O>);
static_assert(!jni::bounded_by<I, N, S>);
static_assert(!jni::bounded_by<jint, N>);
static_assert(jni::bounded_by<Color, Enum<Color>>);
static_assert(!jni::bounded_by<S, Enum<S>>);

// Wildcards are not checked.

static_assert(jni::bounded_by<extends<N>, I>);
static_assert(jni::bounded_by<super<N>, I>);
static_assert(jni::bounded_by<I, extends<S>>);

// check_bounds (a failing check is a static_assert in bounds(), so only passing checks are tested)

static_assert(jni::detail::check_bounds<I>());
static_assert(jni::detail::check_bounds<List<I>>());
static_assert(jni::detail::check_bounds<List<extends<I>>>());
static_assert(jni::detail::check_bounds<EnumSet<Color>>());
static_assert(jni::detail::check_bounds<EnumSet<unbounded>>());
static_assert(jni::detail::check_bounds<List<EnumSet<Color>>>());
static_assert(jni::detail::check_bounds<array<jint>>());
static_assert(jni::detail::check_bounds<array<EnumSet<Color>>>());
static_assert(jni::detail::check_bounds<parameterized<raw_list, I>>());
static_assert(!jni::detail::check_bounds<List<jint>>() && !jni::detail::check_bounds<List<extends<List<jint>>>>());

// ref<T> checks bounds of T.

static_assert(sizeof(jni::ref<EnumSet<Color>>) != 0);

} // namespace
