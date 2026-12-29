#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>
#include <scapix/jni/string.h>
#include <scapix/jni/convert.h>
#include <scapix/jni/java_exception.h>

using Catch::Matchers::StartsWith;

namespace jni = scapix::jni;

namespace {

// Convertible only to std::string or std::u16string, not to a view: like std::filesystem::path on POSIX.

template <typename String>
struct string_wrapper
{
	string_wrapper() = default;
	string_wrapper(String s) : str(std::move(s)) {}
	operator String() const { return str; }

	String str;
};

// jchar is not char16_t on all platforms (unsigned short on Windows, uint16_t on Android),
// and std::basic_string_view<jchar> needs std::char_traits<jchar>, which libc++ 19+ does not provide.

std::u16string to_u16(std::span<const jchar> chars)
{
	return std::u16string(chars.begin(), chars.end());
}

std::string_view to_view(std::span<const char> chars)
{
	return std::string_view(chars.data(), chars.size());
}

// a, U+05D0 (2 bytes), U+0000 (2 bytes: C0 80), U+1F600 as surrogate pair, b
// U+1F600 is two 3 byte sequences in modified UTF-8, but one 4 byte sequence on ART (against JNI spec).

const jchar mixed[] = { 'a', 0x05D0, 0, 0xD83D, 0xDE00, 'b' };

#ifdef __ANDROID__
constexpr std::string_view mixed_utf = "a" "\xD7\x90" "\xC0\x80" "\xF0\x9F\x98\x80" "b";
#else
constexpr std::string_view mixed_utf = "a" "\xD7\x90" "\xC0\x80" "\xED\xA0\xBD" "\xED\xB8\x80" "b";
#endif

} // namespace

TEST_CASE("string::new_string_utf", "[string]")
{
	auto s = jni::string::new_string_utf("hello");

	REQUIRE(s);
	CHECK(s->length() == 5);
	CHECK(s->utf_length() == 5);
}

TEST_CASE("string::new_string", "[string]")
{
	const jchar buf[] = { 'a', 'b', 0x05D0 };
	auto s = jni::string::new_string(buf);

	CHECK(s->length() == 3);
	CHECK(s->utf_length() == 4); // U+05D0 is 2 bytes in (modified) UTF-8
}

TEST_CASE("string::new_string from span", "[string]")
{
	SECTION("array")
	{
		const jchar buf[] = { 'a', 'b', 0x05D0 };
		auto s = jni::string::new_string(std::span(buf));

		CHECK(to_u16(s->chars()) == std::u16string{ u'a', u'b', char16_t(0x05D0) });
	}

	SECTION("subspan (not null terminated)")
	{
		const std::vector<jchar> buf = { 'x', 'a', 'b', 'c', 'y' };
		auto s = jni::string::new_string(std::span(buf).subspan(1, 3));

		CHECK(s->length() == 3);
		CHECK(to_u16(s->chars()) == u"abc");
	}

	SECTION("embedded null")
	{
		const jchar buf[] = { 'a', 0, 'b' };
		auto s = jni::string::new_string(std::span(buf));

		CHECK(s->length() == 3);
		CHECK(s->utf_length() == 4); // U+0000 is 2 bytes (C0 80) in modified UTF-8
		CHECK(to_u16(s->chars()) == std::u16string(u"a\0b", 3));
	}

	SECTION("empty")
	{
		auto s = jni::string::new_string(std::span<const jchar>());

		REQUIRE(s);
		CHECK(s->length() == 0);
	}

	SECTION("round trip from string_chars")
	{
		auto original = jni::string::new_string_utf("hello");
		auto copy = jni::string::new_string(original->chars());

		CHECK(copy != original);
		CHECK(to_u16(copy->chars()) == u"hello");
	}
}

TEST_CASE("string::chars", "[string]")
{
	auto s = jni::string::new_string_utf("abc");

	SECTION("UTF-16")
	{
		auto chars = s->chars();
		REQUIRE(chars.size() == 3);
		CHECK(chars[0] == 'a');
		CHECK(to_u16(chars) == u"abc");
		CHECK_THROWS_AS(chars.at(3), std::out_of_range);

		chars.release();
		CHECK(chars.empty());
	}

	SECTION("modified UTF-8")
	{
		static_assert(std::is_same_v<decltype(s->utf_chars()), jni::string_chars<char>>);

		auto chars = s->utf_chars();
		CHECK(std::string_view(chars.data(), chars.size()) == "abc");
		CHECK(std::string_view(s->utf_chars(2).data(), 2) == "ab");
	}

	SECTION("critical")
	{
		static_assert(std::is_same_v<decltype(s->critical_chars()), jni::string_chars<jchar, true>>);

		{
			auto chars = s->critical_chars();
			CHECK(to_u16(chars) == u"abc");
		}

		// released first: critical_chars(2) asserts on length(), a JNI call not allowed in critical region

		auto chars = s->critical_chars(2);
		CHECK(to_u16(chars) == u"ab");
	}

	SECTION("partial")
	{
		auto chars = s->chars(2);
		CHECK(to_u16(chars) == u"ab");
	}

	SECTION("movable, not copyable")
	{
		using chars_t = jni::string_chars<jchar>;
		static_assert(!std::is_copy_constructible_v<chars_t> && !std::is_copy_assignable_v<chars_t>);
		static_assert(std::is_nothrow_move_constructible_v<chars_t> && std::is_nothrow_move_assignable_v<chars_t>);
		static_assert(std::is_same_v<decltype(std::declval<chars_t>().is_copy()), bool>);

		auto chars = s->chars();
		auto moved = std::move(chars);
		CHECK(chars.empty());
		CHECK(to_u16(moved) == u"abc");

		moved = std::move(chars); // assigning empty chars releases moved
		CHECK(moved.empty());
	}
}

TEST_CASE("string::get_region", "[string]")
{
	auto s = jni::string::new_string_utf("abcdef");

	jchar buf[3];
	s->get_region(1, buf);
	CHECK(to_u16(buf) == u"bcd");

	CHECK_THROWS_WITH(s->get_region(5, buf), StartsWith("java.lang.StringIndexOutOfBoundsException"));
}

TEST_CASE("string::get_utf_region", "[string]")
{
	auto s = jni::string::new_string(mixed);
	REQUIRE(to_view(s->utf_chars()) == mixed_utf);

	char buf[3 * 6 + 1];
	std::ranges::fill(buf, 'x'); // result does not depend on previous contents

	CHECK(to_view(s->get_utf_region(0, 6, buf)) == mixed_utf);
	CHECK(to_view(s->get_utf_region(1, 2, buf)) == "\xD7\x90" "\xC0\x80");
	CHECK(to_view(s->get_utf_region(3, 1, buf)) == "\xED\xA0\xBD"); // lone high surrogate
	CHECK(s->get_utf_region(6, 0, buf).empty());

	char small[3 * 2];
	CHECK_THROWS_AS(s->get_utf_region(0, 2, small), std::length_error);

	CHECK_THROWS_WITH(s->get_utf_region(5, 3, buf), StartsWith("java.lang.StringIndexOutOfBoundsException"));
	CHECK_THROWS_WITH(s->get_utf_region(0, -1, buf), StartsWith("java.lang.StringIndexOutOfBoundsException"));
}

TEST_CASE("string::utf_string", "[string]")
{
	auto s = jni::string::new_string(mixed);
	const std::string utf = s->utf_string();

	CHECK(utf == mixed_utf);
	CHECK(static_cast<jsize>(utf.size()) == s->utf_length());
	CHECK(jni::string::new_string(std::span<const jchar>())->utf_string().empty());
}

TEST_CASE("string conversion", "[string][convert]")
{
	SECTION("ASCII")
	{
		auto j = jni::convert_jni<jni::string>(std::string("hello world"));
		std::string s = j;
		CHECK(s == "hello world");
	}

	SECTION("empty")
	{
		auto j = jni::convert_jni<jni::string>(std::string());
		REQUIRE(j);
		CHECK(j->length() == 0);
		std::string s = j;
		CHECK(s.empty());
	}

	SECTION("non-ASCII round trip")
	{
		const std::string original = "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D \xF0\x9F\x98\x80"; // Hebrew + emoji (4 byte UTF-8)
		auto j = jni::convert_jni<jni::string>(original);
		CHECK(to_u16(j->chars()) == u"\u05E9\u05DC\u05D5\u05DD \U0001F600");
		std::string s = j;
		CHECK(s == original);
	}

	SECTION("embedded null")
	{
		const std::string original("a\0b", 3);
		auto j = jni::convert_jni<jni::string>(original);
		CHECK(to_u16(j->chars()) == std::u16string(u"a\0b", 3));
		std::string s = j;
		CHECK(s == original);
	}

	SECTION("unpaired surrogates are replaced with U+FFFD")
	{
		const jchar chars[] = { 'a', 0xD800, 'b', 0xDC00, 0xDC00, 0xD800 };
		std::string s = jni::string::new_string(chars);
		CHECK(s == "a" "\xEF\xBF\xBD" "b" "\xEF\xBF\xBD" "\xEF\xBF\xBD" "\xEF\xBF\xBD");
	}

	SECTION("ill-formed UTF-8 is replaced with U+FFFD, once per maximal subpart")
	{
		auto java = [](std::string_view s) { return to_u16(jni::ref<jni::string>(std::string(s))->chars()); };

		CHECK(java("\xFF") == u"\uFFFD");
		CHECK(java("a\xE2\x82") == u"a\uFFFD"); // truncated
		CHECK(java("\xE2\x82" "b") == u"\uFFFDb");
		CHECK(java("\xF0\x9F\x98") == u"\uFFFD");
		CHECK(java("\xC0\x80") == u"\uFFFD\uFFFD"); // overlong
		CHECK(java("\xE0\x80\x80") == u"\uFFFD\uFFFD\uFFFD"); // overlong
		CHECK(java("\xED\xA0\x80") == u"\uFFFD\uFFFD\uFFFD"); // surrogate
		CHECK(java("\xF4\x90\x80\x80") == u"\uFFFD\uFFFD\uFFFD\uFFFD"); // above U+10FFFF
		CHECK(java("\x80" "a") == u"\uFFFDa"); // continuation byte without lead
	}

	SECTION("long strings: transcoded in chunks, surrogate pair split between chunks")
	{
		constexpr auto chunk = static_cast<std::size_t>(jni::convert_string::chunk_size);

		for (std::size_t prefix : { chunk - 2, chunk - 1, chunk, chunk + 1, 2 * chunk - 1 })
		{
			const std::string original = std::string(prefix, 'a') + "\xF0\x9F\x98\x80" "b";
			auto j = jni::convert_jni<jni::string>(original);
			CHECK(j->length() == static_cast<jsize>(prefix + 3));
			std::string s = j;
			CHECK(s == original);
		}

		std::string original;
		for (int i = 0; i < 1000; ++i)
			original += "a\xD7\x90\xE4\xB8\xAD\xF0\x9F\x98\x80";

		auto j = jni::convert_jni<jni::string>(original);
		CHECK(j->length() == 5000);
		std::string s = j;
		CHECK(s == original);
	}

	SECTION("null ref converts to empty string")
	{
		jni::ref<jni::string> j;
		std::string s = j;
		CHECK(s.empty());
	}
}

TEST_CASE("string conversion: std::u16string", "[string][convert]")
{
	SECTION("round trip")
	{
		const std::u16string original = u"a\u05D0\U0001F600";
		auto j = jni::convert_jni<jni::string>(original);
		CHECK(to_u16(j->chars()) == original);
		std::u16string s = j;
		CHECK(s == original);
	}

	SECTION("empty")
	{
		auto j = jni::convert_jni<jni::string>(std::u16string());
		REQUIRE(j);
		CHECK(j->length() == 0);
		std::u16string s = j;
		CHECK(s.empty());
	}

	SECTION("embedded null")
	{
		const std::u16string original(u"a\0b", 3);
		auto j = jni::convert_jni<jni::string>(original);
		CHECK(j->length() == 3);
		std::u16string s = j;
		CHECK(s == original);
	}

	SECTION("unpaired surrogates are preserved")
	{
		const std::u16string original{ u'a', char16_t(0xD800), u'b', char16_t(0xDC00), char16_t(0xDC00), char16_t(0xD800) };
		auto j = jni::convert_jni<jni::string>(original);
		CHECK(to_u16(j->chars()) == original);
		std::u16string s = j;
		CHECK(s == original);
	}

	SECTION("literal")
	{
		auto j = jni::convert_jni<jni::string>(u"abc");
		CHECK(to_u16(j->chars()) == u"abc");
	}

	SECTION("null ref converts to empty string")
	{
		jni::ref<jni::string> j;
		std::u16string s = j;
		CHECK(s.empty());
	}

	SECTION("std::vector")
	{
		const std::vector<std::u16string> original{ u"a", u"\u05D0" };
		auto j = jni::convert_jni<jni::array<jni::string>>(original);
		std::vector<std::u16string> v = j;
		CHECK(v == original);
	}
}

TEST_CASE("string conversion: views", "[string][convert]")
{
	using ref = jni::ref<jni::string>;

	// C++ to Java only: view of a temporary string would dangle.

	static_assert(std::is_convertible_v<std::string_view, ref>);
	static_assert(std::is_convertible_v<std::u16string_view, ref>);
	static_assert(!std::is_convertible_v<ref, std::string_view>);
	static_assert(!std::is_convertible_v<ref, std::u16string_view>);

	SECTION("std::string_view")
	{
		auto j = jni::convert_jni<jni::string>(std::string_view("a\xD7\x90" "bc").substr(0, 3)); // not null terminated
		CHECK(to_u16(j->chars()) == u"a\u05D0");
	}

	SECTION("std::u16string_view")
	{
		auto j = jni::convert_jni<jni::string>(std::u16string_view(u"a\u05D0bc").substr(0, 2));
		CHECK(to_u16(j->chars()) == u"a\u05D0");
	}

	SECTION("default constructed view converts to empty string")
	{
		auto j = jni::convert_jni<jni::string>(std::string_view());
		REQUIRE(j);
		CHECK(j->length() == 0);

		auto j16 = jni::convert_jni<jni::string>(std::u16string_view());
		REQUIRE(j16);
		CHECK(j16->length() == 0);
	}

	SECTION("std::vector")
	{
		auto j = jni::convert_jni<jni::array<jni::string>>(std::vector<std::string_view>{ "a", "b" });
		std::vector<std::string> v = j;
		CHECK(v == std::vector<std::string>{ "a", "b" });
	}
}

TEST_CASE("string conversion: types convertible to strings", "[string][convert]")
{
	SECTION("std::string")
	{
		using wrapper = string_wrapper<std::string>;
		static_assert(!std::is_convertible_v<wrapper, std::string_view>);

		auto j = jni::convert_jni<jni::string>(wrapper("a\xD7\x90"));
		CHECK(to_u16(j->chars()) == u"a\u05D0");
		CHECK(jni::convert_cpp<wrapper>(j).str == "a\xD7\x90");
	}

	SECTION("std::u16string")
	{
		using wrapper = string_wrapper<std::u16string>;
		static_assert(!std::is_convertible_v<wrapper, std::u16string_view>);

		auto j = jni::convert_jni<jni::string>(wrapper(u"a\u05D0"));
		CHECK(to_u16(j->chars()) == u"a\u05D0");
		CHECK(jni::convert_cpp<wrapper>(j).str == u"a\u05D0");
	}

	SECTION("literal")
	{
		auto j = jni::convert_jni<jni::string>("abc");
		CHECK(to_u16(j->chars()) == u"abc");
	}
}
