/*
	scapix/jni/convert.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_CONVERT_H
#define SCAPIX_JNI_CONVERT_H

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>
#include <map>
#include <set>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <scapix/core/meta/for_each.h>
#include <scapix/jni/ref.h>
#include <scapix/jni/string.h>
#include <scapix/jni/detail/size.h>
#include <scapix/jni/detail/utf.h>
#include <scapix/jni/array.h>
#include <scapix/jni/struct.h>
#include <scapix/jni/cast.h>
#include <scapix/jni/range.h>
#include <scapix/jni/generics.h>

namespace scapix::jni {

template <object_type J, typename T>
struct convert<J, std::shared_ptr<T>>
{
	static std::shared_ptr<T> cpp(ref<J> value)
	{
		return std::make_shared<T>(convert_cpp<T>(value));
	}

	static local_ref<J> jni(const std::shared_ptr<T>& value)
	{
		if (!value)
			return nullptr;

		return convert_jni<J>(*value);
	}
};

namespace detail {

// enum -> its underlying type, other type -> itself.

template <typename T>
struct representation
{
	using type = T;
};

template <typename T>
	requires std::is_enum_v<T>
struct representation<T> : std::underlying_type<T> {};

template <typename T>
using representation_t = typename representation<T>::type;

} // namespace detail

// Same type, or integers (or enum) of the same size: values are converted by static_cast, arrays are copied as memory.

template <typename Cpp, typename Jni>
concept same_representation = primitive<Jni> &&
	(std::same_as<Cpp, Jni> || (std::integral<Jni> && std::integral<detail::representation_t<Cpp>> && sizeof(Cpp) == sizeof(Jni)));

template <typename Jni, same_representation<Jni> Cpp>
struct convert<Jni, Cpp>
{
	static Cpp cpp(Jni value)
	{
		return static_cast<Cpp>(value);
	}

	static Jni jni(Cpp value)
	{
		return static_cast<Jni>(value);
	}
};

// Transcoded in C++, standard UTF-8 <-> UTF-16, ill-formed input replaced with U+FFFD (see detail/utf.h).

struct convert_string
{
	static constexpr jsize chunk_size = 1024;

	static std::string cpp(ref<string> obj)
	{
		const jsize length = obj->length();
		std::string str;
		jchar in[chunk_size];
		char out[3 * chunk_size]; // UTF-16 code unit: at most 3 UTF-8 bytes

		// UTF-16 code unit: at least 1 UTF-8 byte (short strings: one append, exact size).

		if (length > chunk_size)
			str.reserve(static_cast<std::size_t>(length));

		for (jsize start = 0; start < length;)
		{
			jsize size = (std::min)(chunk_size, length - start);
			obj->get_region(start, std::span(in, static_cast<std::size_t>(size)));

			// Surrogate pair split between chunks: high surrogate goes to the next chunk.

			if (start + size < length && detail::is_high_surrogate(in[size - 1]))
				--size;

			str.append(out, detail::utf16_to_utf8(std::span<const jchar>(in, static_cast<std::size_t>(size)), out));
			start += size;
		}

		return str;
	}

	static local_ref<string> jni(std::string_view str)
	{
		// UTF-16 code units: at most one per UTF-8 byte.

		jchar stack[chunk_size];
		const auto heap = str.size() > chunk_size ? std::make_unique_for_overwrite<jchar[]>(str.size()) : nullptr;
		jchar* buf = heap ? heap.get() : stack;

		return string::new_string(std::span<const jchar>(buf, detail::utf8_to_utf16(str, buf)));
	}
};

// UTF-16 code units are copied as is: no transcoding, unpaired surrogates are preserved.

struct convert_u16string
{
	static_assert(sizeof(char16_t) == sizeof(jchar));

	static std::u16string cpp(ref<string> obj)
	{
		std::u16string str(static_cast<std::size_t>(obj->length()), char16_t());
		obj->get_region(0, std::span(reinterpret_cast<jchar*>(str.data()), str.size()));
		return str;
	}

	static local_ref<string> jni(std::u16string_view str)
	{
		return string::new_string(std::span(reinterpret_cast<const jchar*>(str.data()), str.size()));
	}
};

template <typename T, typename Char>
concept string_like =
	std::convertible_to<const T&, std::basic_string_view<Char>> ||
	std::convertible_to<const T&, std::basic_string<Char>>;

template <typename Converter, typename Char, typename Cpp>
struct convert_string_like
{
	// Not available for views: it would return a view of a destroyed string.

	static std::basic_string<Char> cpp(ref<string> obj)
		requires (!std::same_as<Cpp, std::basic_string_view<Char>>)
	{
		return Converter::cpp(obj);
	}

	static local_ref<string> jni(const Cpp& value)
	{
		if constexpr (std::convertible_to<const Cpp&, std::basic_string_view<Char>>)
		{
			return Converter::jni(value);
		}
		else
		{
			const std::basic_string<Char> str = value;
			return Converter::jni(str);
		}
	}
};

template <object_convertible_to<string> J, string_like<char> Cpp>
struct convert<J, Cpp> : convert_string_like<convert_string, char, Cpp> {};

// Types convertible to both UTF-8 and UTF-16 strings are converted as UTF-8.

template <object_convertible_to<string> J, string_like<char16_t> Cpp>
	requires (!string_like<Cpp, char>)
struct convert<J, Cpp> : convert_string_like<convert_u16string, char16_t, Cpp> {};

// Boxed primitives: Java class -> primitive type, and method returning it.

namespace detail {

template <primitive Primitive, fixed_string Method>
struct boxed_type
{
	using type = Primitive;
	static constexpr auto method = Method;
};

template <fixed_string ClassName> struct boxed;
template <> struct boxed<"java/lang/Boolean"> : boxed_type<jboolean, "booleanValue"> {};
template <> struct boxed<"java/lang/Byte"> : boxed_type<jbyte, "byteValue"> {};
template <> struct boxed<"java/lang/Character"> : boxed_type<jchar, "charValue"> {};
template <> struct boxed<"java/lang/Short"> : boxed_type<jshort, "shortValue"> {};
template <> struct boxed<"java/lang/Integer"> : boxed_type<jint, "intValue"> {};
template <> struct boxed<"java/lang/Long"> : boxed_type<jlong, "longValue"> {};
template <> struct boxed<"java/lang/Float"> : boxed_type<jfloat, "floatValue"> {};
template <> struct boxed<"java/lang/Double"> : boxed_type<jdouble, "doubleValue"> {};

} // namespace detail

// Boolean is converted only to and from bool, and bool only to and from Boolean.

template <typename Cpp, typename Jni>
concept boxed_representation = same_representation<Cpp, Jni> &&
	std::same_as<detail::representation_t<Cpp>, bool> == std::same_as<Jni, jboolean>;

template <object_type J, boxed_representation<typename detail::boxed<class_name_v<J>>::type> Cpp>
struct convert<J, Cpp>
{
	using boxed_object = object<class_name_v<J>>;
	using boxed_traits = detail::boxed<class_name_v<J>>;
	using primitive_type = typename boxed_traits::type;

	static Cpp cpp(ref<boxed_object> obj)
	{
		return convert_cpp<Cpp>(obj->template call_method<boxed_traits::method, primitive_type()>());
	}

	static local_ref<boxed_object> jni(Cpp value)
	{
		return boxed_object::template call_static_method<"valueOf", boxed_object(primitive_type)>(convert_jni<primitive_type>(value));
	}
};

template <primitive J, same_representation<J> T, typename A>
	requires (!std::same_as<T, bool>)
struct convert<array<J>, std::vector<T, A>>
{
	static std::vector<T, A> cpp(ref<array<J>> a)
	{
		const auto size = a->size();
		std::vector<T, A> v(size);
		a->get_region(0, std::span(reinterpret_cast<J*>(v.data()), v.size()));
		return v;
	}

	static local_ref<array<J>> jni(const std::vector<T, A>& v)
	{
		auto a = array<J>::new_array(detail::to_jsize(v.size()));
		a->set_region(0, std::span(reinterpret_cast<const J*>(v.data()), v.size()));
		return a;
	}
};

template <typename A>
struct convert<array<jboolean>, std::vector<bool, A>>
{
	static std::vector<bool, A> cpp(ref<array<jboolean>> a)
	{
		auto e = a->critical_elements();
		return std::vector<bool, A>(e.begin(), e.end());
	}

	static local_ref<array<jboolean>> jni(const std::vector<bool, A>& v)
	{
		const auto size = detail::to_jsize(v.size());
		auto a = array<jboolean>::new_array(size);
		auto e = a->writable_critical_elements(size);
		std::copy(v.begin(), v.end(), e.begin());
		return a;
	}
};

template <object_type J, typename T, typename A>
struct convert<array<J>, std::vector<T, A>>
{
	static std::vector<T, A> cpp(ref<array<J>> a)
	{
		const auto size = a->size();
		std::vector<T, A> v;
		v.reserve(size);

		for (jsize i = 0; i < size; ++i)
			v.push_back(convert_cpp<T>(a[i].get()));

		return v;
	}

	static local_ref<array<J>> jni(const std::vector<T, A>& v)
	{
		const auto size = detail::to_jsize(v.size());
		auto a = array<J>::new_array(size);

		for (jsize i = 0; i < size; ++i)
			a[i] = convert_jni<J>(v[i]);

		return a;
	}
};

// Java collection types, with base classes used by converters.

using java_util_collection = object<"java/util/Collection", java_lang_iterable>;
using java_util_set = object<"java/util/Set", java_util_collection>;
using java_util_map = object<"java/util/Map">;
using java_util_map_entry = object<"java/util/Map$Entry">;
using java_util_treemap = object<"java/util/TreeMap", java_util_map>;
using java_util_hashmap = object<"java/util/HashMap", java_util_map>;
using java_util_treeset = object<"java/util/TreeSet", java_util_set>;
using java_util_hashset = object<"java/util/HashSet", java_util_set>;

namespace detail {

// Java class created from C++ container.

template <typename Cpp> struct container_class;
template <typename ...T> struct container_class<std::map<T...>> { using type = java_util_treemap; };
template <typename ...T> struct container_class<std::set<T...>> { using type = java_util_treeset; };
template <typename ...T> struct container_class<std::unordered_map<T...>> { using type = java_util_hashmap; };
template <typename ...T> struct container_class<std::unordered_set<T...>> { using type = java_util_hashset; };

template <typename Cpp>
using container_class_t = typename container_class<Cpp>::type;

// J: this class or its interface, any C++ type (like parameterized<java_util_map, K, V> or java::util::Map<K, V>) with N type arguments.

template <typename Cpp, typename J, std::size_t N>
concept container_of =
	(same_class_as<J, container_class_t<Cpp>> || same_class_as<J, std::tuple_element_t<0, base_classes_t<container_class_t<Cpp>>>>) &&
	std::tuple_size_v<type_arguments_t<J>> == N;

template <typename Cpp>
local_ref<container_class_t<Cpp>> new_container(const Cpp& c)
{
	using type = container_class_t<Cpp>;

	// Initial capacity to hold all elements without rehashing (default load factor 0.75).

	if constexpr (requires { typename Cpp::hasher; })
		return new_object<type, void(jint)>(static_cast<jint>((std::min<std::size_t>)((c.size() * 4 + 2) / 3, (std::numeric_limits<jint>::max)())));
	else
		return new_object<type, void()>();
}

// Calls f(local_ref<E>) for each element of Java collection, after reserving space for them in C++ container (if it can).
// toArray() is one Java call, while Java iterator needs two (hasNext() and next()) for each element.

template <typename E, typename Container, typename F>
void for_each_element(ref<java_util_collection> collection, Container& container, F f)
{
	auto elements = collection->call_method<"toArray", array<object<>>()>();
	const jsize size = elements->size();

	if constexpr (requires { container.reserve(std::size_t()); })
		container.reserve(static_cast<std::size_t>(size));

	for (jsize i = 0; i < size; ++i)
		f(static_pointer_cast<E>(elements[i].get()));
}

} // namespace detail

// Each direction is available when elements convert in that direction. cpp() accepts any java.util.Set or java.util.Map.

template <typename J, detail::container_of<J, 1> Set>
struct convert<J, Set>
{
	using JE = std::tuple_element_t<0, detail::type_arguments_t<J>>;
	using E = typename Set::value_type;

	static Set cpp(ref<> obj)
		requires std::is_convertible_v<local_ref<JE>, E>
	{
		Set s;

		detail::for_each_element<JE>(static_pointer_cast<java_util_collection>(obj), s, [&](local_ref<JE> e)
		{
			s.emplace_hint(s.end(), convert_cpp<E>(std::move(e)));
		});

		return s;
	}

	static local_ref<detail::container_class_t<Set>> jni(const Set& s)
		requires std::is_convertible_v<const E&, ref<JE>>
	{
		auto obj = detail::new_container(s);
		ref<java_util_collection> collection = obj;

		for (auto& e : s)
			collection->call_method<"add", jboolean(object<>)>(convert_jni<JE>(e));

		return obj;
	}
};

template <typename J, detail::container_of<J, 2> Map>
struct convert<J, Map>
{
	using JK = std::tuple_element_t<0, detail::type_arguments_t<J>>;
	using JV = std::tuple_element_t<1, detail::type_arguments_t<J>>;
	using K = typename Map::key_type;
	using V = typename Map::mapped_type;

	static Map cpp(ref<> obj)
		requires (std::is_convertible_v<local_ref<JK>, K> && std::is_convertible_v<local_ref<JV>, V>)
	{
		Map m;
		auto entries = static_pointer_cast<java_util_map>(obj)->call_method<"entrySet", java_util_set()>();

		detail::for_each_element<java_util_map_entry>(entries, m, [&](local_ref<java_util_map_entry> e)
		{
			m.emplace_hint
			(
				m.end(),
				convert_cpp<K>(e->call_method<"getKey", erased<JK>()>()),
				convert_cpp<V>(e->call_method<"getValue", erased<JV>()>())
			);
		});

		return m;
	}

	static local_ref<detail::container_class_t<Map>> jni(const Map& m)
		requires (std::is_convertible_v<const K&, ref<JK>> && std::is_convertible_v<const V&, ref<JV>>)
	{
		auto obj = detail::new_container(m);
		ref<java_util_map> map = obj;

		for (auto& [k, v] : m)
			map->call_method<"put", object<>(object<>, object<>)>(convert_jni<JK>(k), convert_jni<JV>(v));

		return obj;
	}
};

template <typename Jni, typename Struct>
	requires is_struct_v<Struct>
struct convert<Jni, Struct>
{
	using struct_object = object<struct_<Struct>::class_name>;
	using fields = typename struct_<Struct>::fields;

	static local_ref<struct_object> jni(const Struct& value)
	{
		auto obj = new_object<struct_object, void()>();

		meta::for_each<fields>([&]<typename Field>()
		{
			obj->template set_field<Field::name, typename Field::type>(convert_jni<typename Field::type>(value.*Field::ptr));
		});

		return obj;
	}

	static Struct cpp(ref<struct_object> value)
	{
		Struct obj;

		meta::for_each<fields>([&]<typename Field>()
		{
			obj.*Field::ptr = convert_cpp<std::remove_cvref_t<decltype(obj.*Field::ptr)>>(value->template get_field<Field::name, typename Field::type>());
		});

		return obj;
	}
};

} // namespace scapix::jni

#endif // SCAPIX_JNI_CONVERT_H
