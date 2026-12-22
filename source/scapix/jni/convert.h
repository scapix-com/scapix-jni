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

template <typename J, typename T>
struct convert<ref<J>, std::shared_ptr<T>>
{
	static std::shared_ptr<T> cpp(ref<J> value)
	{
		return std::make_shared<T>(convert_cpp<T>(value));
	}

	static ref<J> jni(const std::shared_ptr<T>& value)
	{
		if (!value)
			return nullptr;

		return convert_jni<ref<J>>(*value);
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

	static ref<string> jni(std::string_view str)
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

	static ref<string> jni(std::u16string_view str)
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
		return Converter::cpp(std::move(obj));
	}

	static ref<string> jni(const Cpp& value)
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

template <string_like<char> Cpp, object_convertible_to<string> J>
struct convert<ref<J>, Cpp> : convert_string_like<convert_string, char, Cpp> {};

// Types convertible to both UTF-8 and UTF-16 strings are converted as UTF-8.

template <string_like<char16_t> Cpp, object_convertible_to<string> J>
	requires (!string_like<Cpp, char>)
struct convert<ref<J>, Cpp> : convert_string_like<convert_u16string, char16_t, Cpp> {};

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
struct convert<ref<J>, Cpp>
{
	using boxed_object = object<class_name_v<J>>;
	using boxed_traits = detail::boxed<class_name_v<J>>;
	using primitive_type = typename boxed_traits::type;

	static Cpp cpp(ref<boxed_object> obj)
	{
		return convert_cpp<Cpp>(obj->template call_method<boxed_traits::method, primitive_type()>());
	}

	static ref<boxed_object> jni(Cpp value)
	{
		return boxed_object::template call_static_method<"valueOf", ref<boxed_object>(primitive_type)>(convert_jni<primitive_type>(value));
	}
};

template <primitive J, same_representation<J> T, typename A>
	requires (!std::same_as<T, bool>)
struct convert<ref<array<J>>, std::vector<T, A>>
{
	static std::vector<T, A> cpp(ref<array<J>> a)
	{
		const auto size = a->size();
		std::vector<T, A> v(size);
		a->get_region(0, std::span(reinterpret_cast<J*>(v.data()), v.size()));
		return v;
	}

	static ref<array<J>> jni(const std::vector<T, A>& v)
	{
		auto a = array<J>::new_array(detail::to_jsize(v.size()));
		a->set_region(0, std::span(reinterpret_cast<const J*>(v.data()), v.size()));
		return a;
	}
};

template <typename A>
struct convert<ref<array<jboolean>>, std::vector<bool, A>>
{
	static std::vector<bool, A> cpp(ref<array<jboolean>> a)
	{
		auto e = a->critical_elements();
		return std::vector<bool, A>(e.begin(), e.end());
	}

	static ref<array<jboolean>> jni(const std::vector<bool, A>& v)
	{
		const auto size = detail::to_jsize(v.size());
		auto a = array<jboolean>::new_array(size);
		auto e = a->writable_critical_elements(size);
		std::copy(v.begin(), v.end(), e.begin());
		return a;
	}
};

template <object_type J, typename T, typename A>
struct convert<ref<array<J>>, std::vector<T, A>>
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

	static ref<array<J>> jni(const std::vector<T, A>& v)
	{
		const auto size = detail::to_jsize(v.size());
		auto a = array<J>::new_array(size);

		for (jsize i = 0; i < size; ++i)
			a[i] = convert_jni<ref<J>>(v[i]);

		return a;
	}
};

// Java collection types, with base classes used by converters.
// Converters match any type of the same Java class (same_class_as),
// for example object<"java/util/HashMap"> or generated java::util::HashMap.

using java_util_collection = object<"java/util/Collection", java_lang_iterable>;
using java_util_set = object<"java/util/Set", java_util_collection>;
using java_util_map = object<"java/util/Map">;
using java_util_map_entry = object<"java/util/Map$Entry">;
using java_util_treemap = object<"java/util/TreeMap", java_util_map>;
using java_util_hashmap = object<"java/util/HashMap", java_util_map>;
using java_util_treeset = object<"java/util/TreeSet", java_util_set>;
using java_util_hashset = object<"java/util/HashSet", java_util_set>;

namespace detail {

// Initial capacity for HashMap/HashSet to hold size elements without rehashing (default load factor 0.75).

inline jint hash_capacity(std::size_t size)
{
	return static_cast<jint>((std::min<std::size_t>)((size * 4 + 2) / 3, (std::numeric_limits<jint>::max)()));
}

template <typename JavaClass>
ref<JavaClass> new_container(std::size_t size)
{
	if constexpr (same_class_as<JavaClass, java_util_hashmap> || same_class_as<JavaClass, java_util_hashset>)
		return new_object<JavaClass, void(jint)>(hash_capacity(size));
	else
		return new_object<JavaClass, void()>();
}

// Calls f(ref<E>) for each element of Java collection, after reserving space for them in C++ container (if it can).
// toArray() is one Java call, while Java iterator needs two (hasNext() and next()) for each element.

template <typename E, typename Container, typename F>
void for_each_element(ref<java_util_collection> collection, Container& container, F f)
{
	auto elements = collection->call_method<"toArray", ref<array<object<>>>()>();
	const jsize size = elements->size();

	if constexpr (requires { container.reserve(std::size_t()); })
		container.reserve(static_cast<std::size_t>(size));

	for (jsize i = 0; i < size; ++i)
		f(static_pointer_cast<E>(elements[i].get()));
}

} // namespace detail

// JavaClass: class to create. cpp() accepts any java.util.Set or java.util.Map.

template <typename JavaClass, typename JE, typename Set>
struct convert_set
{
	static Set cpp(ref<> obj)
	{
		Set s;

		detail::for_each_element<JE>(static_pointer_cast<java_util_collection>(obj), s, [&](ref<JE> e)
		{
			s.emplace_hint(s.end(), convert_cpp<typename Set::value_type>(std::move(e)));
		});

		return s;
	}

	static ref<JavaClass> jni(const Set& s)
	{
		auto obj = detail::new_container<JavaClass>(s.size());
		ref<java_util_collection> collection = obj;

		for (auto& e : s)
			collection->call_method<"add", jboolean(ref<>)>(convert_jni<ref<JE>>(e));

		return obj;
	}
};

template <typename JavaClass, typename JK, typename JV, typename Map>
struct convert_map
{
	static Map cpp(ref<> obj)
	{
		Map m;
		auto entries = static_pointer_cast<java_util_map>(obj)->call_method<"entrySet", ref<java_util_set>()>();

		detail::for_each_element<java_util_map_entry>(entries, m, [&](ref<java_util_map_entry> e)
		{
			m.emplace_hint
			(
				m.end(),
				convert_cpp<typename Map::key_type>(e->call_method<"getKey", ref<erased<JK>>()>()),
				convert_cpp<typename Map::mapped_type>(e->call_method<"getValue", ref<erased<JV>>()>())
			);
		});

		return m;
	}

	static ref<JavaClass> jni(const Map& m)
	{
		auto obj = detail::new_container<JavaClass>(m.size());
		ref<java_util_map> map = obj;

		for (auto& [k, v] : m)
			map->call_method<"put", ref<>(ref<>, ref<>)>(convert_jni<ref<JK>>(k), convert_jni<ref<JV>>(v));

		return obj;
	}
};

// Specializations match any type of the same Java class, see above:
// either the class created from this C++ container (used by generated bindings), or the interface.

template <typename J, typename JavaClass, typename Interface>
concept class_or_interface = same_class_as<J, JavaClass> || same_class_as<J, Interface>;

template <class_or_interface<java_util_treemap, java_util_map> J, typename JK, typename JV, typename K, typename V, typename C, typename A>
struct convert<ref<parameterized<J, JK, JV>>, std::map<K, V, C, A>>
	: convert_map<java_util_treemap, JK, JV, std::map<K, V, C, A>> {};

template <class_or_interface<java_util_hashmap, java_util_map> J, typename JK, typename JV, typename K, typename V, typename H, typename KE, typename A>
struct convert<ref<parameterized<J, JK, JV>>, std::unordered_map<K, V, H, KE, A>>
	: convert_map<java_util_hashmap, JK, JV, std::unordered_map<K, V, H, KE, A>> {};

template <class_or_interface<java_util_treeset, java_util_set> J, typename JE, typename K, typename C, typename A>
struct convert<ref<parameterized<J, JE>>, std::set<K, C, A>>
	: convert_set<java_util_treeset, JE, std::set<K, C, A>> {};

template <class_or_interface<java_util_hashset, java_util_set> J, typename JE, typename K, typename H, typename KE, typename A>
struct convert<ref<parameterized<J, JE>>, std::unordered_set<K, H, KE, A>>
	: convert_set<java_util_hashset, JE, std::unordered_set<K, H, KE, A>> {};

template <typename Jni, typename Struct>
	requires is_struct_v<Struct>
struct convert<Jni, Struct>
{
	using struct_object = object<struct_<Struct>::class_name>;
	using fields = typename struct_<Struct>::fields;

	static ref<struct_object> jni(const Struct& value)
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
