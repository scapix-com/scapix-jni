/*
	scapix/jni/convert.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_CONVERT_H
#define SCAPIX_JNI_CONVERT_H

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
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
	// null handled by convert_cpp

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

template <primitive Jni, typename Cpp>
	requires (std::is_integral_v<Jni> && std::is_integral_v<Cpp> && sizeof(Jni) == sizeof(Cpp)) || std::is_same_v<Jni, Cpp>
struct convert<Jni, Cpp>
{
	static Cpp cpp(Jni v)
	{
		return v;
	}

	static Jni jni(Cpp v)
	{
		return v;
	}
};

template <typename Jni, typename Cpp>
	requires std::is_integral_v<Jni> && std::is_enum_v<Cpp> && (sizeof(Jni) == sizeof(Cpp))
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

template <typename J, typename Cpp>
	requires std::is_enum_v<Cpp>
struct convert<ref<J>, Cpp>
{
	using underlying = std::underlying_type_t<Cpp>;

	static Cpp cpp(ref<J> value)
	{
		return static_cast<Cpp>(convert_cpp<underlying>(value));
	}

	static ref<J> jni(Cpp value)
	{
		return convert_jni<ref<J>>(static_cast<underlying>(value));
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
			jsize size = std::min(chunk_size, length - start);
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

		if (str.size() > static_cast<std::size_t>(std::numeric_limits<jsize>::max()))
			throw std::length_error("scapix::jni::convert_string::jni");

		jchar stack[chunk_size];
		const auto heap = str.size() > chunk_size ? std::make_unique_for_overwrite<jchar[]>(str.size()) : nullptr;
		jchar* buf = heap ? heap.get() : stack;

		return string::new_string(std::span<const jchar>(buf, detail::utf8_to_utf16(str, buf)));
	}
};

template <std::convertible_to<std::string> Cpp, object_convertible_to<string> J>
struct convert<ref<J>, Cpp> : convert_string
{
};

// Views convert only from C++ to Java: there is no cpp(), it would return a view of a destroyed string.

template <object_convertible_to<string> J>
struct convert<ref<J>, std::string_view>
{
	static ref<string> jni(std::string_view str)
	{
		return convert_string::jni(str);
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
		if (str.size() > static_cast<std::size_t>(std::numeric_limits<jsize>::max()))
			throw std::length_error("scapix::jni::convert_u16string::jni");

		return string::new_string(std::span(reinterpret_cast<const jchar*>(str.data()), str.size()));
	}
};

// Types convertible to both std::string and std::u16string use convert_string.

template <std::convertible_to<std::u16string> Cpp, object_convertible_to<string> J>
	requires (!std::convertible_to<Cpp, std::string>)
struct convert<ref<J>, Cpp> : convert_u16string
{
};

template <object_convertible_to<string> J>
struct convert<ref<J>, std::u16string_view>
{
	static ref<string> jni(std::u16string_view str)
	{
		return convert_u16string::jni(str);
	}
};

template <fixed_string ClassName, typename CppPrimitive, typename JniPrimitive, fixed_string MethodName>
struct convert_primitive_object
{
	static CppPrimitive cpp(ref<object<ClassName>> obj)
	{
		return obj->template call_method<MethodName, JniPrimitive()>();
	}

	static ref<object<ClassName>> jni(CppPrimitive value)
	{
		return object<ClassName>::template call_static_method<"valueOf", ref<object<ClassName>>(JniPrimitive)>(value);
	}
};

template <typename T>
concept integer = std::is_integral_v<T> && !std::same_as<T, bool>;

template <typename T, typename I>
concept same_size_integer = integer<T> && integer<I> && sizeof(T) == sizeof(I);

template <object_convertible_to<object<"java/lang/Boolean">> J>
struct convert<ref<J>, bool> : convert_primitive_object<"java/lang/Boolean", bool, jboolean, "booleanValue"> {};

template <same_size_integer<std::int8_t> Cpp, object_convertible_to<object<"java/lang/Byte">> J>
struct convert<ref<J>, Cpp> : convert_primitive_object<"java/lang/Byte", Cpp, jbyte, "byteValue"> {};

template <same_size_integer<std::int16_t> Cpp, object_convertible_to<object<"java/lang/Short">> J>
struct convert<ref<J>, Cpp> : convert_primitive_object<"java/lang/Short", Cpp, jshort, "shortValue"> {};

template <same_size_integer<std::int32_t> Cpp, object_convertible_to<object<"java/lang/Integer">> J>
struct convert<ref<J>, Cpp> : convert_primitive_object<"java/lang/Integer", Cpp, jint, "intValue"> {};

template <same_size_integer<std::int64_t> Cpp, object_convertible_to<object<"java/lang/Long">> J>
struct convert<ref<J>, Cpp> : convert_primitive_object<"java/lang/Long", Cpp, jlong, "longValue"> {};

template <object_convertible_to<object<"java/lang/Float">> J>
struct convert<ref<J>, float> : convert_primitive_object<"java/lang/Float", float, jfloat, "floatValue"> {};

template <object_convertible_to<object<"java/lang/Double">> J>
struct convert<ref<J>, double> : convert_primitive_object<"java/lang/Double", double, jdouble, "doubleValue"> {};

template <primitive J, typename T, typename A>
struct convert<ref<array<J>>, std::vector<T, A>>
{
	static_assert(sizeof(J) == sizeof(T));

	static std::vector<T, A> cpp(ref<array<J>> a)
	{
		const auto size = a->size();
		std::vector<T, A> v(size);
		a->get_region(0, std::span(reinterpret_cast<J*>(v.data()), v.size()));
		return v;
	}

	static ref<array<J>> jni(const std::vector<T, A>& v)
	{
		auto a = array<J>::new_array(static_cast<jsize>(v.size()));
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
		const auto size = static_cast<jsize>(v.size());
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
		const auto size = static_cast<jsize>(v.size());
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

template <typename JC>
ref<JC> new_container(std::size_t size)
{
	if constexpr (same_class_as<JC, java_util_hashmap> || same_class_as<JC, java_util_hashset>)
		return new_object<JC, void(jint)>(hash_capacity(size));
	else
		return new_object<JC, void()>();
}

} // namespace detail

// JC: concrete Java class to create, JI: Java type of the converted reference (both with base classes)

template <typename JC, typename JI, typename JE, typename Set>
struct convert_set
{
	static Set cpp(ref<JI> c)
	{
		Set s;

		for (ref<JE> e : range<JE>(c))
			s.emplace_hint(s.end(), convert_cpp<typename Set::value_type>(e));

		return s;
	}

	static ref<JI> jni(const Set& s)
	{
		auto c = detail::new_container<JC>(s.size());
		ref<java_util_collection> collection = c;

		for (auto& e : s)
			collection->call_method<"add", jboolean(ref<>)>(convert_jni<ref<JE>>(e));

		return std::move(c);
	}
};

template <typename JC, typename JI, typename JK, typename JV, typename Map>
struct convert_map
{
	static Map cpp(ref<JI> jm)
	{
		Map m;
		ref<java_util_map> map = jm;

		for (ref<> e : range(map->call_method<"entrySet", ref<java_util_set>()>()))
		{
			auto entry = static_pointer_cast<java_util_map_entry>(e);

			m.emplace_hint
			(
				m.end(),
				convert_cpp<typename Map::key_type>(static_pointer_cast<JK>(entry->call_method<"getKey", ref<>()>())),
				convert_cpp<typename Map::mapped_type>(static_pointer_cast<JV>(entry->call_method<"getValue", ref<>()>()))
			);
		}

		return m;
	}

	static ref<JI> jni(const Map& m)
	{
		auto jm = detail::new_container<JC>(m.size());
		ref<java_util_map> map = jm;

		for (auto& [k, v] : m)
			map->call_method<"put", ref<>(ref<>, ref<>)>(convert_jni<ref<JK>>(k), convert_jni<ref<JV>>(v));

		return std::move(jm);
	}
};

// Specializations match any type of the same Java class, see above.

template <same_class_as<java_util_treemap> J, typename JK, typename JV, typename K, typename V, typename C, typename A>
struct convert<ref<parameterized<J, JK, JV>>, std::map<K, V, C, A>>
	: convert_map<java_util_treemap, java_util_treemap, JK, JV, std::map<K, V, C, A>> {};

// currently used only manually, not in generated bindings

template <same_class_as<java_util_map> J, typename JK, typename JV, typename K, typename V, typename C, typename A>
struct convert<ref<parameterized<J, JK, JV>>, std::map<K, V, C, A>>
	: convert_map<java_util_treemap, java_util_map, JK, JV, std::map<K, V, C, A>> {};

template <same_class_as<java_util_hashmap> J, typename JK, typename JV, typename K, typename V, typename H, typename KE, typename A>
struct convert<ref<parameterized<J, JK, JV>>, std::unordered_map<K, V, H, KE, A>>
	: convert_map<java_util_hashmap, java_util_hashmap, JK, JV, std::unordered_map<K, V, H, KE, A>> {};

template <same_class_as<java_util_treeset> J, typename JE, typename K, typename C, typename A>
struct convert<ref<parameterized<J, JE>>, std::set<K, C, A>>
	: convert_set<java_util_treeset, java_util_treeset, JE, std::set<K, C, A>> {};

template <same_class_as<java_util_hashset> J, typename JE, typename K, typename H, typename KE, typename A>
struct convert<ref<parameterized<J, JE>>, std::unordered_set<K, H, KE, A>>
	: convert_set<java_util_hashset, java_util_hashset, JE, std::unordered_set<K, H, KE, A>> {};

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
