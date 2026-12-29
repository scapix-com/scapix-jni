#ifndef SCAPIX_JNI_TESTS_TEST_GENERICS_H
#define SCAPIX_JNI_TESTS_TEST_GENERICS_H

#include <tuple>
#include <scapix/jni/type_traits.h>
#include <scapix/jni/object.h>

// Generic classes, declared like generated bindings: incomplete, known only by java_api::object_traits.

namespace test_generics {

template <typename E> class Iterable;
template <typename E> class Collection;
template <typename E> class List;
template <typename E> class ArrayList;
template <typename E> class Set;
template <typename E> class TreeSet;
template <typename E> class HashSet;
template <typename K, typename V> class Map;
template <typename K, typename V> class TreeMap;
template <typename K, typename V> class HashMap;
template <typename E> class Enum;
template <typename E> class EnumSet;
class Color;

} // namespace test_generics

template <typename E>
struct scapix::java_api::object_traits<test_generics::Iterable<E>>
{
	static constexpr fixed_string class_name = "java/lang/Iterable";
	using base_classes = std::tuple<scapix::jni::object<>>;
};

template <typename E>
struct scapix::java_api::object_traits<test_generics::Collection<E>>
{
	static constexpr fixed_string class_name = "java/util/Collection";
	using base_classes = std::tuple<test_generics::Iterable<E>>;
};

template <typename E>
struct scapix::java_api::object_traits<test_generics::List<E>>
{
	static constexpr fixed_string class_name = "java/util/List";
	using base_classes = std::tuple<test_generics::Collection<E>>;
};

template <typename E>
struct scapix::java_api::object_traits<test_generics::ArrayList<E>>
{
	static constexpr fixed_string class_name = "java/util/ArrayList";
	using base_classes = std::tuple<test_generics::List<E>>;
};

template <typename E>
struct scapix::java_api::object_traits<test_generics::Set<E>>
{
	static constexpr fixed_string class_name = "java/util/Set";
	using base_classes = std::tuple<test_generics::Collection<E>>;
};

template <typename E>
struct scapix::java_api::object_traits<test_generics::TreeSet<E>>
{
	static constexpr fixed_string class_name = "java/util/TreeSet";
	using base_classes = std::tuple<test_generics::Set<E>>;
};

template <typename E>
struct scapix::java_api::object_traits<test_generics::HashSet<E>>
{
	static constexpr fixed_string class_name = "java/util/HashSet";
	using base_classes = std::tuple<test_generics::Set<E>>;
};

template <typename K, typename V>
struct scapix::java_api::object_traits<test_generics::Map<K, V>>
{
	static constexpr fixed_string class_name = "java/util/Map";
	using base_classes = std::tuple<scapix::jni::object<>>;
};

template <typename K, typename V>
struct scapix::java_api::object_traits<test_generics::TreeMap<K, V>>
{
	static constexpr fixed_string class_name = "java/util/TreeMap";
	using base_classes = std::tuple<test_generics::Map<K, V>>;
};

template <typename K, typename V>
struct scapix::java_api::object_traits<test_generics::HashMap<K, V>>
{
	static constexpr fixed_string class_name = "java/util/HashMap";
	using base_classes = std::tuple<test_generics::Map<K, V>>;
};

// class Enum<E extends Enum<E>>

template <typename E>
struct scapix::java_api::object_traits<test_generics::Enum<E>>
{
	static constexpr fixed_string class_name = "java/lang/Enum";
	using base_classes = std::tuple<scapix::jni::object<>>;

	static constexpr void bounds()
	{
		static_assert(scapix::jni::bounded_by<E, test_generics::Enum<E>>);
	}
};

// class EnumSet<E extends Enum<E>>

template <typename E>
struct scapix::java_api::object_traits<test_generics::EnumSet<E>>
{
	static constexpr fixed_string class_name = "java/util/EnumSet";
	using base_classes = std::tuple<test_generics::Set<E>>;

	static constexpr void bounds()
	{
		static_assert(scapix::jni::bounded_by<E, test_generics::Enum<E>>);
	}
};

// enum Color

template <>
struct scapix::java_api::object_traits<test_generics::Color>
{
	static constexpr fixed_string class_name = "test/Color";
	using base_classes = std::tuple<test_generics::Enum<test_generics::Color>>;
};

#endif // SCAPIX_JNI_TESTS_TEST_GENERICS_H
