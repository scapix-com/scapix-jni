#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include <scapix/jni/convert.h>
#include "test_class.h"
#include "test_generics.h"

namespace jni = scapix::jni;

template <typename J, typename Cpp>
Cpp round_trip(const Cpp& value)
{
	return jni::convert_cpp<Cpp>(jni::convert_jni<J>(value));
}

// Cpp and ref<J> convert to each other.

template <typename Cpp, typename J>
constexpr bool converts = std::is_convertible_v<Cpp, jni::ref<J>> && std::is_convertible_v<jni::ref<J>, Cpp>;

template <typename Cpp, typename J>
constexpr bool converts_any_way = std::is_convertible_v<Cpp, jni::ref<J>> || std::is_convertible_v<jni::ref<J>, Cpp>;

TEST_CASE("convert boxed primitives", "[convert]")
{
	CHECK(round_trip<jni::object<"java/lang/Boolean">>(true) == true);
	CHECK(round_trip<jni::object<"java/lang/Byte">>(std::int8_t(-5)) == -5);
	CHECK(round_trip<jni::object<"java/lang/Character">>(u'\u05D0') == u'\u05D0');
	CHECK(round_trip<jni::object<"java/lang/Short">>(std::int16_t(1000)) == 1000);
	CHECK(round_trip<jni::object<"java/lang/Integer">>(123456) == 123456);
	CHECK(round_trip<jni::object<"java/lang/Long">>(std::int64_t(1) << 40) == std::int64_t(1) << 40);
	CHECK(round_trip<jni::object<"java/lang/Float">>(1.5f) == 1.5f);
	CHECK(round_trip<jni::object<"java/lang/Double">>(2.25) == 2.25);
}

TEST_CASE("convert primitive keeps negative zero", "[convert]")
{
	CHECK(std::signbit(jni::convert_cpp<float>(-0.0f)));
	CHECK(std::signbit(jni::convert_cpp<double>(-0.0)));
}

TEST_CASE("convert enum", "[convert]")
{
	enum class color : std::int32_t { red = 1, green = 2 };

	CHECK(round_trip<jni::object<"java/lang/Integer">>(color::green) == color::green);
	CHECK(jni::convert_jni<jint>(color::green) == 2);
	CHECK(jni::convert_cpp<color>(jint(1)) == color::red);

	enum class flag : bool { off, on };

	CHECK(round_trip<jni::object<"java/lang/Boolean">>(flag::on) == flag::on);
}

TEST_CASE("convert null boxed primitive", "[convert]")
{
	CHECK(jni::convert_cpp<int>(jni::ref<jni::object<"java/lang/Integer">>()) == 0);
	CHECK(jni::convert_cpp<bool>(jni::ref<jni::object<"java/lang/Boolean">>()) == false);
}

TEST_CASE("convert boxed primitives: only same size and kind", "[convert]")
{
	enum class byte_enum : std::uint8_t {};
	enum class bool_enum : bool {};

	STATIC_CHECK(converts<std::uint32_t, jni::object<"java/lang/Integer">>);
	STATIC_CHECK(converts<byte_enum, jni::object<"java/lang/Byte">>);

	STATIC_CHECK_FALSE(converts_any_way<std::int64_t, jni::object<"java/lang/Integer">>);
	STATIC_CHECK_FALSE(converts_any_way<float, jni::object<"java/lang/Integer">>);
	STATIC_CHECK_FALSE(converts_any_way<std::int32_t, jni::object<"java/lang/Float">>);

	// bool is Boolean, not a 1 byte integer.

	STATIC_CHECK_FALSE(converts_any_way<bool, jni::object<"java/lang/Byte">>);
	STATIC_CHECK_FALSE(converts_any_way<bool_enum, jni::object<"java/lang/Byte">>);
	STATIC_CHECK_FALSE(converts_any_way<std::int8_t, jni::object<"java/lang/Boolean">>);
	STATIC_CHECK_FALSE(converts_any_way<byte_enum, jni::object<"java/lang/Boolean">>);
}

TEST_CASE("convert_jni returns requested type", "[convert]")
{
	using map = jni::parameterized<jni::java_util_map, jni::string, jni::string>;

	STATIC_CHECK(std::is_same_v<decltype(jni::convert_jni<map>(std::map<std::string, std::string>())), jni::local_ref<map>>);
	STATIC_CHECK(std::is_same_v<decltype(jni::convert_jni<jni::string>(std::string())), jni::local_ref<jni::string>>);
	STATIC_CHECK(std::is_same_v<decltype(jni::convert_jni<jint>(1)), jint>);
}

TEST_CASE("convert reference to reference: same reference, not converted", "[convert]")
{
	using jni::string;

	auto l = string::new_string_utf("text");
	const jni::ref<string> s = l;
	const jstring h = l.handle();

	SECTION("borrowed")
	{
		CHECK(jni::convert_cpp<jni::ref<string>>(s).handle() == h);
		CHECK(jni::convert_cpp<jni::ref<>>(s).handle() == h);
		CHECK(jni::convert_cpp<jni::ref<string>>(l).handle() == h);

		CHECK(jni::convert_jni<string>(s).handle() == h);
		CHECK(jni::convert_jni<jni::object<>>(s).handle() == h);
		CHECK(jni::convert_jni<jni::erased<string>>(s).handle() == h);
		CHECK(jni::convert_jni<string>(l).handle() == h);

		STATIC_CHECK(std::is_same_v<decltype(jni::convert_jni<jni::object<>>(s)), jni::ref<>>);
		STATIC_CHECK(std::is_same_v<decltype(jni::convert_jni<jni::object<>>(l)), jni::ref<>>);
		STATIC_CHECK(std::is_same_v<decltype(jni::convert_jni<jni::erased<string>>(s)), jni::ref<string>>);
	}

	SECTION("moved")
	{
		auto o = jni::convert_jni<jni::object<>>(std::move(l));
		STATIC_CHECK(std::is_same_v<decltype(o), jni::local_ref<>>);
		CHECK_FALSE(l);
		CHECK(o.handle() == h);

		auto o2 = jni::convert_cpp<jni::local_ref<>>(std::move(o));
		CHECK_FALSE(o);
		CHECK(o2.handle() == h);

		STATIC_CHECK(std::is_same_v<decltype(jni::convert_jni<string>(std::declval<jni::global_ref<string>>())), jni::global_ref<string>>);
	}
}

TEST_CASE("convert_cpp accepts ref, local_ref and global_ref", "[convert]")
{
	using integer = jni::object<"java/lang/Integer">;

	const auto l = jni::string::new_string_utf("text");
	const auto g = l.new_global();

	CHECK(jni::convert_cpp<std::string>(jni::ref(l)) == "text");
	CHECK(jni::convert_cpp<std::string>(l) == "text");
	CHECK(jni::convert_cpp<std::string>(g) == "text");
	CHECK(jni::convert_cpp<std::string>(l.new_local()) == "text");
	CHECK(jni::convert_cpp<std::string>(jni::local_ref<jni::string>()).empty());
	CHECK(jni::convert_cpp<int>(jni::convert_jni<integer>(5)) == 5);
}

// Struct fields are declared with Java types.

struct test_struct
{
	int i;
	std::string s;
};

template <>
struct scapix::jni::struct_<test_struct>
{
	static constexpr fixed_string class_name = "com/scapix/test/TestClass";
	using fields = std::tuple<field<jint, "intField", &test_struct::i>, field<string, "stringField", &test_struct::s>>;
};

TEST_CASE("convert struct", "[convert]")
{
	auto j = jni::convert_jni<test::test_class>(test_struct{ 7, "seven" });
	CHECK(j->get_field<"intField", jint>() == 7);
	CHECK(std::string(j->get_field<"stringField", jni::string>()) == "seven");

	auto c = jni::convert_cpp<test_struct>(j);
	CHECK(c.i == 7);
	CHECK(c.s == "seven");
}

TEST_CASE("convert std::shared_ptr", "[convert]")
{
	auto p = round_trip<jni::string>(std::make_shared<std::string>("shared"));
	REQUIRE(p);
	CHECK(*p == "shared");

	CHECK_FALSE(jni::convert_jni<jni::string>(std::shared_ptr<std::string>()));
}

TEST_CASE("convert std::map", "[convert]")
{
	const std::map<std::string, int> m{ { "one", 1 }, { "two", 2 }, { "three", 3 } };

	SECTION("java.util.TreeMap")
	{
		using map = jni::parameterized<jni::java_util_treemap, jni::string, jni::object<"java/lang/Integer">>;
		auto j = jni::convert_jni<map>(m);
		CHECK(j->call_method<"size", jint()>() == 3);
		CHECK((jni::convert_cpp<std::map<std::string, int>>(j) == m));
	}

	SECTION("java.util.Map")
	{
		using map = jni::parameterized<jni::java_util_map, jni::string, jni::object<"java/lang/Integer">>;
		auto j = jni::convert_jni<map>(m);
		CHECK((jni::convert_cpp<std::map<std::string, int>>(j) == m));
	}
}

TEST_CASE("convert std::set", "[convert]")
{
	using set = jni::parameterized<jni::java_util_treeset, jni::string>;
	const std::set<std::string> s{ "b", "a", "c" };
	auto j = jni::convert_jni<set>(s);
	CHECK(j->call_method<"size", jint()>() == 3);
	CHECK(jni::convert_cpp<std::set<std::string>>(j) == s);
}

TEST_CASE("convert std::unordered_map", "[convert]")
{
	using map = jni::parameterized<jni::java_util_hashmap, jni::string, jni::string>;
	const std::unordered_map<std::string, std::string> m{ { "k1", "v1" }, { "k2", "v2" } };
	auto j = jni::convert_jni<map>(m);
	CHECK((jni::convert_cpp<std::unordered_map<std::string, std::string>>(j) == m));
}

TEST_CASE("convert std::unordered_set", "[convert]")
{
	using set = jni::parameterized<jni::java_util_hashset, jni::object<"java/lang/Integer">>;
	const std::unordered_set<int> s{ 1, 2, 3 };
	auto j = jni::convert_jni<set>(s);
	CHECK(jni::convert_cpp<std::unordered_set<int>>(j) == s);
}

TEST_CASE("convert collections: any type of the same Java class", "[convert]")
{
	// Raw types without base classes, as spelled by generated bindings.

	SECTION("java.util.HashMap")
	{
		using map = jni::parameterized<jni::object<"java/util/HashMap">, jni::string, jni::string>;
		const std::unordered_map<std::string, std::string> m{ { "k1", "v1" }, { "k2", "v2" } };
		auto j = jni::convert_jni<map>(m);
		std::unordered_map<std::string, std::string> r = j;
		CHECK(r == m);
	}

	SECTION("java.util.TreeSet")
	{
		using set = jni::parameterized<jni::object<"java/util/TreeSet">, jni::string>;
		const std::set<std::string> s{ "b", "a" };
		auto j = jni::convert_jni<set>(s);
		std::set<std::string> r = j;
		CHECK(r == s);
	}

	SECTION("java.util.Map")
	{
		using map = jni::parameterized<jni::object<"java/util/Map">, jni::string, jni::object<"java/lang/Integer">>;
		const std::map<std::string, int> m{ { "one", 1 } };
		auto j = jni::convert_jni<map>(m);
		std::map<std::string, int> r = j;
		CHECK(r == m);
	}
}

TEST_CASE("convert collections: interfaces", "[convert]")
{
	using integer = jni::object<"java/lang/Integer">;

	SECTION("java.util.Map")
	{
		using map = jni::parameterized<jni::java_util_map, jni::string, integer>;

		const std::map<std::string, int> m{ { "one", 1 }, { "two", 2 } };
		auto j = jni::convert_jni<map>(m);
		CHECK(j->is_instance_of<jni::java_util_treemap>());
		CHECK(std::map<std::string, int>(j) == m);

		const std::unordered_map<std::string, int> um{ { "one", 1 }, { "two", 2 } };
		auto uj = jni::convert_jni<map>(um);
		CHECK(uj->is_instance_of<jni::java_util_hashmap>());
		CHECK(std::unordered_map<std::string, int>(uj) == um);

		// Any implementation of the interface.

		CHECK(std::map<std::string, int>(uj) == m);
		CHECK(std::unordered_map<std::string, int>(j) == um);
	}

	SECTION("java.util.Set")
	{
		using set = jni::parameterized<jni::java_util_set, integer>;

		const std::set<int> s{ 3, 1, 2 };
		auto j = jni::convert_jni<set>(s);
		CHECK(j->is_instance_of<jni::java_util_treeset>());
		CHECK(std::set<int>(j) == s);

		const std::unordered_set<int> us{ 3, 1, 2 };
		auto uj = jni::convert_jni<set>(us);
		CHECK(uj->is_instance_of<jni::java_util_hashset>());
		CHECK(std::unordered_set<int>(uj) == us);

		CHECK(std::set<int>(uj) == s);
		CHECK(std::unordered_set<int>(j) == us);
	}

	SECTION("class is not created from other C++ container")
	{
		STATIC_CHECK_FALSE(converts_any_way<std::map<int, int>, jni::parameterized<jni::java_util_hashmap, integer, integer>>);
		STATIC_CHECK_FALSE(converts_any_way<std::unordered_set<int>, jni::parameterized<jni::java_util_treeset, integer>>);
	}
}

TEST_CASE("convert collections: empty, null and many elements", "[convert]")
{
	using integer = jni::object<"java/lang/Integer">;
	using map = jni::parameterized<jni::java_util_hashmap, integer, jni::string>;
	using set = jni::parameterized<jni::java_util_treeset, integer>;

	SECTION("empty")
	{
		auto m = jni::convert_jni<map>(std::unordered_map<int, std::string>());
		REQUIRE(m);
		CHECK(std::unordered_map<int, std::string>(m).empty());

		auto s = jni::convert_jni<set>(std::set<int>());
		REQUIRE(s);
		CHECK(std::set<int>(s).empty());
	}

	SECTION("null reference converts to empty container")
	{
		CHECK(std::unordered_map<int, std::string>(jni::ref<map>()).empty());
		CHECK(std::set<int>(jni::ref<set>()).empty());
	}

	SECTION("null value converts to default value")
	{
		auto m = jni::convert_jni<map>(std::unordered_map<int, std::string>());
		jni::ref<jni::java_util_map>(m)->call_method<"put", jni::object<>(jni::object<>, jni::object<>)>(jni::ref<integer>(1), nullptr);
		CHECK((std::unordered_map<int, std::string>(m) == std::unordered_map<int, std::string>{ { 1, "" } }));
	}

	SECTION("many elements")
	{
		std::unordered_map<int, std::string> m;
		std::set<int> s;

		for (int i = 0; i < 5000; ++i)
		{
			m.emplace(i, std::to_string(i));
			s.insert(i);
		}

		CHECK(std::unordered_map<int, std::string>(jni::ref<map>(m)) == m);
		CHECK(std::set<int>(jni::ref<set>(s)) == s);
	}
}

TEST_CASE("convert collections: reference elements are local_ref", "[convert]")
{
	// Each element owns its reference. Containers of ref do not compile: elements would dangle.

	using ref = jni::local_ref<jni::string>;

	SECTION("std::vector")
	{
		auto j = jni::convert_jni<jni::array<jni::string>>(std::vector<std::string>{ "a" });
		auto v = jni::convert_cpp<std::vector<ref>>(j);
		REQUIRE(v.size() == 1);
		CHECK(std::string(v[0]) == "a");
	}

	SECTION("std::unordered_set")
	{
		auto j = jni::convert_jni<jni::parameterized<jni::java_util_set, jni::string>>(std::unordered_set<std::string>{ "a" });
		auto s = jni::convert_cpp<std::unordered_set<ref>>(j);
		REQUIRE(s.size() == 1);
		CHECK(std::string(*s.begin()) == "a");
	}

	SECTION("std::unordered_map")
	{
		auto j = jni::convert_jni<jni::parameterized<jni::java_util_map, jni::string, jni::string>>(std::unordered_map<std::string, std::string>{ { "k", "v" } });
		auto m = jni::convert_cpp<std::unordered_map<ref, ref>>(j);
		REQUIRE(m.size() == 1);
		CHECK(std::string(m.begin()->first) == "k");
		CHECK(std::string(m.begin()->second) == "v");
	}
}

TEST_CASE("convert std::vector: only elements of the same size and kind", "[convert]")
{
	enum class color : std::int32_t { red = 1, green = 2 };

	const std::vector<color> v{ color::green, color::red };
	auto j = jni::convert_jni<jni::array<jint>>(v);
	CHECK(std::vector<int>(j) == std::vector<int>{ 2, 1 });
	CHECK(std::vector<color>(j) == v);

	STATIC_CHECK(converts<std::vector<std::uint32_t>, jni::array<jint>>);
	STATIC_CHECK(converts<std::vector<bool>, jni::array<jboolean>>);

	STATIC_CHECK_FALSE(converts_any_way<std::vector<float>, jni::array<jint>>);
	STATIC_CHECK_FALSE(converts_any_way<std::vector<int>, jni::array<jfloat>>);
	STATIC_CHECK_FALSE(converts_any_way<std::vector<double>, jni::array<jlong>>);
	STATIC_CHECK_FALSE(converts_any_way<std::vector<short>, jni::array<jint>>);
	STATIC_CHECK_FALSE(converts_any_way<std::vector<bool>, jni::array<jbyte>>);
}

TEST_CASE("convert collections: generic types", "[convert][generics]")
{
	using namespace test_generics;
	using integer = jni::object<"java/lang/Integer">;

	const std::map<std::string, int> m{ { "one", 1 }, { "two", 2 } };
	const std::unordered_map<std::string, int> um{ { "one", 1 }, { "two", 2 } };
	const std::set<std::string> s{ "b", "a" };
	const std::unordered_set<std::string> us{ "b", "a" };

	SECTION("java.util.Map")
	{
		auto j = jni::convert_jni<Map<jni::string, integer>>(m);
		CHECK(jni::ref<>(j)->is_instance_of<jni::java_util_treemap>());
		std::map<std::string, int> r = j;
		CHECK(r == m);
	}

	SECTION("java.util.TreeMap")
	{
		auto j = jni::convert_jni<TreeMap<jni::string, integer>>(m);
		std::map<std::string, int> r = j;
		CHECK(r == m);
	}

	SECTION("java.util.HashMap")
	{
		auto j = jni::convert_jni<HashMap<jni::string, integer>>(um);
		std::unordered_map<std::string, int> r = j;
		CHECK(r == um);
	}

	SECTION("java.util.TreeSet")
	{
		auto j = jni::convert_jni<TreeSet<jni::string>>(s);
		std::set<std::string> r = j;
		CHECK(r == s);
	}

	SECTION("java.util.HashSet")
	{
		auto j = jni::convert_jni<HashSet<jni::string>>(us);
		std::unordered_set<std::string> r = j;
		CHECK(r == us);
	}

	SECTION("wildcard type arguments: Java to C++ only")
	{
		jni::local_ref<Map<jni::extends<jni::string>, jni::extends<integer>>> j = jni::convert_jni<Map<jni::string, integer>>(m);
		std::map<std::string, int> r = j;
		CHECK(r == m);
	}
}

// Each direction is available when elements convert in that direction.

namespace {

using namespace test_generics;
using integer = jni::object<"java/lang/Integer">;
using map = std::map<std::string, int>;

static_assert(jni::has_convert_cpp<Map<jni::extends<jni::string>, jni::extends<integer>>, map>);
static_assert(!jni::has_convert_jni<Map<jni::extends<jni::string>, jni::extends<integer>>, map>);
static_assert(!jni::has_convert_cpp<Map<jni::super<jni::string>, integer>, map>);
static_assert(jni::has_convert_cpp<jni::extends<Set<jni::string>>, std::set<std::string>>);
static_assert(!jni::has_convert_jni<jni::extends<Set<jni::string>>, std::set<std::string>>);
static_assert(!jni::has_convert_jni<Map<jni::string, jni::string>, map>);
static_assert(!jni::has_convert_cpp<HashMap<jni::string, integer>, map>);
static_assert(!jni::has_convert_cpp<List<jni::string>, std::set<std::string>>);

} // namespace
