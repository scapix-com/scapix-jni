#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <exception>
#include <stdexcept>
#include <scapix/jni/vm_exception.h>
#include <scapix/jni/string.h>
#include <scapix/jni/detail/exception.h>
#include <scapix/jni/module.h>

#include "test_class.h"

using namespace test;
using Catch::Matchers::ContainsSubstring;

TEST_CASE("Java exception is thrown as vm_exception", "[exception]")
{
	try
	{
		test_class::call_static_method<"throwIllegalState", void(jni::ref<jni::string>)>("bad state");
		FAIL("exception expected");
	}
	catch (const jni::vm_exception& e)
	{
		CHECK_THAT(e.what(), ContainsSubstring("java.lang.IllegalStateException"));
		CHECK_THAT(e.what(), ContainsSubstring("bad state"));

		CHECK(e.instance_of<jni::object<"java/lang/IllegalStateException", jni::throwable>>());
		CHECK(e.instance_of<jni::object<"java/lang/RuntimeException", jni::throwable>>());
		CHECK_FALSE(e.instance_of<jni::object<"java/io/IOException", jni::throwable>>());
		CHECK(e.get());
	}

	// exception was cleared
	CHECK_FALSE(jni::detail::env()->ExceptionCheck());
}

TEST_CASE("exception from constructor", "[exception]")
{
	using integer = jni::object<"java/lang/Integer">;
	CHECK_THROWS_AS((jni::new_object<integer, void(jni::ref<jni::string>)>("not a number")), jni::vm_exception);
}

TEST_CASE("throwable::throw_", "[exception]")
{
	using runtime_exception = jni::object<"java/lang/RuntimeException", jni::throwable>;

	auto ex = jni::new_object<runtime_exception, void(jni::ref<jni::string>)>("thrown from C++");
	ex->throw_();

	REQUIRE(jni::detail::env()->ExceptionCheck());
	CHECK_THROWS_WITH(jni::detail::check_exception(), ContainsSubstring("thrown from C++"));
	CHECK_FALSE(jni::detail::env()->ExceptionCheck());
}

namespace {

struct custom_error {};

using illegal_state_exception = jni::object<"java/lang/IllegalStateException", jni::throwable>;

}

namespace exception_test {

struct custom_std_error : std::runtime_error
{
	using std::runtime_error::runtime_error;
};

} // namespace exception_test

TEST_CASE("detail::exception_message", "[exception]")
{
	SECTION("std::exception: type and what()")
	{
		CHECK(jni::detail::exception_message(std::make_exception_ptr(std::runtime_error("message"))) == "std::runtime_error: message");
	}

	SECTION("std::exception: dynamic type")
	{
		CHECK(jni::detail::exception_message(std::make_exception_ptr(exception_test::custom_std_error("message"))) == "exception_test::custom_std_error: message");
	}

	SECTION("nested exception: followed by cause")
	{
		std::exception_ptr p;

		try
		{
			try
			{
				throw std::logic_error("inner");
			}
			catch (...)
			{
				std::throw_with_nested(std::runtime_error("outer"));
			}
		}
		catch (...)
		{
			p = std::current_exception();
		}

	#if defined(_MSC_VER) && defined(__clang__)
		// clang-cl: copy of exception made by std::rethrow_exception() loses nested_exception::nested_ptr()
		CHECK_THAT(jni::detail::exception_message(p), ContainsSubstring(": outer"));
	#else
		CHECK_THAT(jni::detail::exception_message(p), ContainsSubstring(": outer; caused by: std::logic_error: inner"));
	#endif
	}

	SECTION("other exception: type name")
	{
	#if __has_include(<cxxabi.h>)
		CHECK(jni::detail::exception_message(std::make_exception_ptr(custom_error())) == "(anonymous namespace)::custom_error");
	#else
		CHECK(jni::detail::exception_message(std::make_exception_ptr(custom_error())) == "unknown C++ exception");
	#endif
	}
}

TEST_CASE("detail::set_pending_runtime_exception(exception_ptr)", "[exception]")
{
	SECTION("std::exception: message is type and what()")
	{
		jni::detail::set_pending_runtime_exception(std::make_exception_ptr(std::runtime_error("thrown from C++")));
		CHECK_THROWS_WITH(jni::detail::check_exception(), ContainsSubstring("java.lang.RuntimeException: std::runtime_error: thrown from C++"));
	}

	SECTION("other exception: message is type name")
	{
		jni::detail::set_pending_runtime_exception(std::make_exception_ptr(custom_error()));
	#if __has_include(<cxxabi.h>)
		CHECK_THROWS_WITH(jni::detail::check_exception(), ContainsSubstring("java.lang.RuntimeException: (anonymous namespace)::custom_error"));
	#else
		CHECK_THROWS_WITH(jni::detail::check_exception(), ContainsSubstring("java.lang.RuntimeException: unknown C++ exception"));
	#endif
	}

#ifdef SCAPIX_JNI_STANDARD_UTF8
	SECTION("message is standard UTF-8")
	{
		const char* message = "U+1F600 \xF0\x9F\x98\x80";
		jni::detail::set_pending_runtime_exception(std::make_exception_ptr(std::runtime_error(message)));
		CHECK_THROWS_WITH(jni::detail::check_exception(), ContainsSubstring(message));
	}
#endif

	CHECK_FALSE(jni::detail::env()->ExceptionCheck());
}

// On Android, on_load() describes and clears the exception.

#ifndef ANDROID

TEST_CASE("on_load: C++ exception from init is thrown as RuntimeException", "[exception]")
{
	SECTION("std::exception")
	{
		CHECK(jni::on_load(jni::detail::jvm(), nullptr, [] { throw std::runtime_error("init failed"); }) == JNI_ERR);
		CHECK_THROWS_WITH(jni::detail::check_exception(), ContainsSubstring("java.lang.RuntimeException: std::runtime_error: init failed"));
	}

	SECTION("other exception")
	{
		CHECK(jni::on_load(jni::detail::jvm(), nullptr, [] { throw custom_error(); }) == JNI_ERR);
	#if __has_include(<cxxabi.h>)
		CHECK_THROWS_WITH(jni::detail::check_exception(), ContainsSubstring("java.lang.RuntimeException: (anonymous namespace)::custom_error"));
	#else
		CHECK_THROWS_WITH(jni::detail::check_exception(), ContainsSubstring("java.lang.RuntimeException: unknown C++ exception"));
	#endif
	}

	SECTION("Java exception: original Java exception, not wrapped")
	{
		CHECK(jni::on_load(jni::detail::jvm(), nullptr, [] { test_class::call_static_method<"throwIllegalState", void(jni::ref<jni::string>)>("init failed"); }) == JNI_ERR);

		try
		{
			jni::detail::check_exception();
			FAIL("exception expected");
		}
		catch (const jni::vm_exception& e)
		{
			CHECK(e.instance_of<illegal_state_exception>());
			CHECK_THAT(e.what(), ContainsSubstring("init failed"));
		}
	}

	CHECK_FALSE(jni::detail::env()->ExceptionCheck());
}

#endif // ANDROID

TEST_CASE("class_::throw_new", "[exception]")
{
	jni::object<"java/lang/UnsupportedOperationException">::class_object()->throw_new("unsupported");
	CHECK_THROWS_WITH(jni::detail::check_exception(), ContainsSubstring("java.lang.UnsupportedOperationException: unsupported"));
}
