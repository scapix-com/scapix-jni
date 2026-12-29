#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <limits>
#include <numeric>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include <scapix/jni/array.h>
#include <scapix/jni/string.h>
#include <scapix/jni/convert.h>
#include <scapix/jni/java_exception.h>
#include <scapix/jni/cast.h>
#include <scapix/jni/detail/size.h>

using Catch::Matchers::StartsWith;

namespace jni = scapix::jni;

template <typename Elements>
concept can_abort = requires (Elements& e) { e.abort(); };

TEST_CASE("primitive array", "[array]")
{
	auto a = jni::array<jint>::new_array(5);

	REQUIRE(a);
	CHECK(a->size() == 5);
	CHECK_FALSE(a->empty());
	CHECK(jni::array<jint>::new_array(0)->empty());

	SECTION("elements are read-only, writable_elements are writable")
	{
		static_assert(std::is_same_v<decltype(a->elements()), jni::array_elements<const jint>>);
		static_assert(std::is_same_v<decltype(a->writable_elements()), jni::array_elements<jint>>);
		static_assert(std::is_same_v<decltype(a->critical_elements()), jni::array_elements<const jint, true>>);
		static_assert(std::is_same_v<decltype(a->writable_critical_elements()), jni::array_elements<jint, true>>);
	}

	SECTION("new array is zero initialized")
	{
		auto e = a->elements();
		CHECK(std::all_of(e.begin(), e.end(), [](jint i) { return i == 0; }));
	}

	SECTION("writable elements are written back on destruction")
	{
		{
			auto e = a->writable_elements();
			std::iota(e.begin(), e.end(), 10);
		}

		jint buf[5];
		a->get_region(0, buf);
		CHECK(buf[0] == 10);
		CHECK(buf[4] == 14);
	}

	SECTION("release() writes back before destruction")
	{
		auto e = a->writable_elements();
		e[0] = 42;
		e.release();
		CHECK(e.empty());

		jint value;
		a->get_region(0, std::span(&value, 1));
		CHECK(value == 42);
	}

	SECTION("abort() releases without writing back")
	{
		static_assert(can_abort<jni::array_elements<jint>>);
		static_assert(!can_abort<jni::array_elements<const jint>>);

		auto e = a->writable_elements();

		// change made to the array while the elements are held: not overwritten by unchanged elements

		const jint in[] = { 42 };
		a->set_region(0, in);

		e.abort();
		CHECK(e.empty());

		jint value;
		a->get_region(0, std::span(&value, 1));
		CHECK(value == 42);
	}

	SECTION("const ref does not make elements read-only (shallow const)")
	{
		const jni::ref<jni::array<jint>> c = a;
		c->writable_elements()[2] = 3;

		jint value;
		c->get_region(2, std::span(&value, 1));
		CHECK(value == 3);
	}

	SECTION("critical elements")
	{
		{
			auto e = a->writable_critical_elements();
			e[1] = 7;
		}

		jint value;
		a->get_region(1, std::span(&value, 1));
		CHECK(value == 7);

		auto e = a->critical_elements(2);
		CHECK(e.size() == 2);
		CHECK(e[1] == 7);
	}

	SECTION("movable, not copyable")
	{
		using elements_t = jni::array_elements<jint>;
		static_assert(!std::is_copy_constructible_v<elements_t> && !std::is_copy_assignable_v<elements_t>);
		static_assert(std::is_nothrow_move_constructible_v<elements_t> && std::is_nothrow_move_assignable_v<elements_t>);
		static_assert(std::is_same_v<decltype(std::declval<elements_t>().is_copy()), bool>);

		auto e = a->writable_elements();
		auto moved = std::move(e);
		CHECK(e.empty());
		CHECK(moved.size() == 5);

		moved[2] = 3;
		moved = std::move(e); // assigning empty elements releases moved, writing back
		CHECK(moved.empty());

		jint value;
		a->get_region(2, std::span(&value, 1));
		CHECK(value == 3);
	}

	SECTION("at() checks range")
	{
		auto e = a->elements();
		CHECK_THROWS_AS(e.at(5), std::out_of_range);
	}

	SECTION("set_region / get_region")
	{
		const jint in[] = { 1, 2, 3 };
		a->set_region(2, in);

		jint out[5];
		a->get_region(0, out);
		CHECK(std::vector<jint>(out, out + 5) == std::vector<jint>{ 0, 0, 1, 2, 3 });

		CHECK_THROWS_WITH(a->set_region(4, in), StartsWith("java.lang.ArrayIndexOutOfBoundsException"));
	}
}

TEST_CASE("primitive array element types", "[array]")
{
	CHECK(jni::array<jboolean>::new_array(1)->size() == 1);
	CHECK(jni::array<jbyte>::new_array(2)->size() == 2);
	CHECK(jni::array<jchar>::new_array(3)->size() == 3);
	CHECK(jni::array<jshort>::new_array(4)->size() == 4);
	CHECK(jni::array<jlong>::new_array(5)->size() == 5);
	CHECK(jni::array<jfloat>::new_array(6)->size() == 6);
	CHECK(jni::array<jdouble>::new_array(7)->size() == 7);
}

TEST_CASE("object array", "[array]")
{
	auto a = jni::array<jni::string>::new_array(3);

	REQUIRE(a);
	CHECK(a->size() == 3);
	CHECK_FALSE(a->empty());
	CHECK_FALSE(a[0].get());

	a[0] = jni::string::new_string_utf("zero");
	a[1] = jni::string::new_string_utf("one");
	a[2] = jni::string::new_string_utf("two");

	CHECK(a[1]->length() == 3);

	SECTION("iteration")
	{
		std::vector<std::string> v;

		for (auto&& i : *a)
			v.push_back(i.get());

		CHECK(v == std::vector<std::string>{ "zero", "one", "two" });
	}

	SECTION("reverse iteration")
	{
		std::vector<std::string> v;

		for (auto i = a->rbegin(); i != a->rend(); ++i)
			v.push_back((*i).get());

		CHECK(v == std::vector<std::string>{ "two", "one", "zero" });
	}

	SECTION("iterator arithmetic")
	{
		auto b = a->begin();
		auto e = a->end();

		CHECK(e - b == 3);
		CHECK(b < e);
		CHECK(std::string(b[2].get()) == "two");
	}

	SECTION("ranges algorithms write elements")
	{
		static_assert(std::random_access_iterator<jni::array<jni::string>::iterator>);
		static_assert(std::indirectly_writable<jni::array<jni::string>::iterator, jni::ref<jni::string>>);
		static_assert(std::same_as<std::iter_value_t<jni::array<jni::string>::iterator>, jni::local_ref<jni::string>>);
		static_assert(std::same_as<std::iter_common_reference_t<jni::array<jni::string>::iterator>, jni::ref<jni::string>>);
		static_assert(std::permutable<jni::array<jni::string>::iterator>);

		std::ranges::reverse(*a);
		CHECK(std::string(a[0].get()) == "two");
		CHECK(std::string(a[2].get()) == "zero");

		std::vector<jni::local_ref<jni::string>> v;
		v.push_back(jni::string::new_string_utf("x"));
		v.push_back(jni::string::new_string_utf("y"));
		std::ranges::copy(v, a->begin());
		CHECK(std::string(a[0].get()) == "x");
		CHECK(std::string(a[1].get()) == "y");
	}

	SECTION("at() checks range")
	{
		CHECK_THROWS_AS(a->at(3), std::out_of_range);
		CHECK_THROWS_AS(a->at(-1), std::out_of_range);
	}

	SECTION("element accepts only convertible references")
	{
		using reference = jni::array<jni::object<"java/lang/Comparable">>::reference;
		static_assert(std::is_assignable_v<reference, jni::ref<jni::string>>);
		static_assert(!std::is_assignable_v<reference, jni::ref<jni::object<>>>);
		static_assert(!std::is_assignable_v<reference, jni::ref<jni::object<"java/lang/Runnable">>>);
	}

	SECTION("const ref writes elements (shallow const)")
	{
		const jni::ref<jni::array<jni::string>> c = a;
		c[0] = jni::string::new_string_utf("x");
		(*c)[1] = jni::string::new_string_utf("y");
		CHECK(std::string(a[0].get()) == "x");
		CHECK(std::string(a[1].get()) == "y");
	}

	SECTION("element is an argument of ref parameter")
	{
		auto length = [](jni::ref<jni::string> s) { return s->length(); };
		auto same = [&](jni::ref<> o) { return o == a[0].get(); };

		CHECK(length(a[0]) == 4);
		CHECK(same(a[0]));

		for (const auto& i : *a)
			CHECK(length(i) >= 3);

		static_assert(!std::is_convertible_v<jni::array<jni::object<>>::reference, jni::ref<jni::string>>);
	}

	SECTION("element is read as local_ref")
	{
		jni::local_ref<jni::string> s = a[1];
		CHECK(std::string(s) == "one");

		jni::local_ref<> o = a[1].get();
		CHECK(o == s);
	}

	SECTION("init value")
	{
		auto b = jni::array<jni::string>::new_array(2, jni::string::new_string_utf("x"));
		CHECK(std::string(b[0].get()) == "x");
		CHECK(b[0].get() == b[1].get());
	}

	SECTION("storing wrong type throws ArrayStoreException")
	{
		auto objects = jni::static_pointer_cast<jni::array<jni::object<>>>(a);
		CHECK_THROWS_WITH((objects[0] = jni::new_object<jni::object<>, void()>()), StartsWith("java.lang.ArrayStoreException"));
	}
}

TEST_CASE("C++ size is not truncated to jsize", "[array][string]")
{
	constexpr auto max = static_cast<std::size_t>((std::numeric_limits<jsize>::max)());

	STATIC_CHECK(jni::detail::to_jsize(0) == 0);
	STATIC_CHECK(jni::detail::to_jsize(max) == (std::numeric_limits<jsize>::max)());
	CHECK_THROWS_AS(jni::detail::to_jsize(max + 1), std::length_error);
	CHECK_THROWS_AS(jni::detail::to_jsize((std::numeric_limits<std::size_t>::max)()), std::length_error);

	// Size is checked before data is accessed.

	static const jchar c = 'a';
	CHECK_THROWS_AS(jni::string::new_string(std::span(&c, max + 1)), std::length_error);

	static const jbyte b = 1;
	auto a = jni::array<jbyte>::new_array(1);
	CHECK_THROWS_AS(a->set_region(0, std::span(&b, max + 1)), std::length_error);
}

TEST_CASE("array conversion", "[array][convert]")
{
	SECTION("std::vector<int>")
	{
		const std::vector<int> v{ 1, 2, 3, 4 };
		auto j = jni::convert_jni<jni::array<jint>>(v);
		CHECK(j->size() == 4);
		std::vector<int> r = j;
		CHECK(r == v);
	}

	SECTION("std::vector<double>")
	{
		const std::vector<double> v{ 1.5, -2.25 };
		auto j = jni::convert_jni<jni::array<jdouble>>(v);
		std::vector<double> r = j;
		CHECK(r == v);
	}

	SECTION("std::vector<bool>")
	{
		const std::vector<bool> v{ true, false, true };
		auto j = jni::convert_jni<jni::array<jboolean>>(v);
		std::vector<bool> r = j;
		CHECK(r == v);
	}

	SECTION("std::vector<std::string>")
	{
		const std::vector<std::string> v{ "a", "bb", "ccc" };
		auto j = jni::convert_jni<jni::array<jni::string>>(v);
		std::vector<std::string> r = j;
		CHECK(r == v);
	}

	SECTION("nested std::vector")
	{
		const std::vector<std::vector<std::string>> v{ { "a" }, {}, { "b", "c" } };
		auto j = jni::convert_jni<jni::array<jni::array<jni::string>>>(v);
		std::vector<std::vector<std::string>> r = j;
		CHECK(r == v);
	}

	SECTION("empty")
	{
		auto j = jni::convert_jni<jni::array<jint>>(std::vector<int>());
		REQUIRE(j);
		CHECK(j->size() == 0);
	}
}
