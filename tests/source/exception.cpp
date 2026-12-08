#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <concepts>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <scapix/jni/error.h>
#include <scapix/jni/java_exception.h>
#include <scapix/jni/string.h>
#include <scapix/jni/local_frame.h>
#include <scapix/jni/detail/exception.h>
#include <scapix/jni/cpp_exception.h>
#include <scapix/jni/module.h>

#include "test_class.h"

using namespace test;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::StartsWith;

namespace {

struct custom_error {};

using illegal_state_exception = jni::object<"java/lang/IllegalStateException", jni::throwable>;

void throw_illegal_state(const char* message)
{
	test_class::call_static_method<"throwIllegalState", void(jni::ref<jni::string>)>(message);
}

}

namespace exception_test {

struct custom_std_error : std::runtime_error
{
	using std::runtime_error::runtime_error;
};

} // namespace exception_test

static_assert(std::derived_from<jni::error, std::runtime_error>);
static_assert(std::derived_from<jni::java_exception, jni::error>);
static_assert(std::is_nothrow_copy_constructible_v<jni::java_exception>);

TEST_CASE("Java exception is thrown as jni::java_exception", "[exception]")
{
	try
	{
		throw_illegal_state("bad state");
		FAIL("exception expected");
	}
	catch (const jni::java_exception& e)
	{
		CHECK(std::string_view(e.what()) == "java.lang.IllegalStateException: bad state");
		CHECK(e.throwable());
		CHECK(e.instance_of<illegal_state_exception>());
		CHECK(e.instance_of<jni::object<"java/lang/RuntimeException", jni::throwable>>());
		CHECK_FALSE(e.instance_of<jni::object<"java/io/IOException", jni::throwable>>());
	}

	CHECK_FALSE(jni::detail::env()->ExceptionCheck());
}

TEST_CASE("JNI error is thrown as jni::error, or jni::java_exception with pending Java exception", "[exception]")
{
	try
	{
		jni::detail::check_result(jint(JNI_ERR));
		FAIL("exception expected");
	}
	catch (const jni::error& e)
	{
		CHECK(std::string_view(e.what()) == "JNI function failed");
		CHECK_FALSE(dynamic_cast<const jni::java_exception*>(&e));
	}

	illegal_state_exception::class_object()->set_pending_new("pending");

	try
	{
		jni::detail::check_result(jint(JNI_ERR));
		FAIL("exception expected");
	}
	catch (const jni::java_exception& e)
	{
		CHECK(std::string_view(e.what()) == "java.lang.IllegalStateException: pending");
		CHECK(e.instance_of<illegal_state_exception>());
	}

	CHECK_FALSE(jni::detail::env()->ExceptionCheck());
}

TEST_CASE("jni::java_exception(throwable): thrown from C++, its Java exception is set pending", "[exception]")
{
	jni::java_exception e(jni::new_object<illegal_state_exception, void(jni::ref<jni::string>)>("from C++"));
	CHECK(std::string_view(e.what()) == "java.lang.IllegalStateException: from C++");
	CHECK(e.instance_of<illegal_state_exception>());

	jni::detail::set_pending_exception(std::make_exception_ptr(e));
	CHECK_THROWS_WITH(jni::detail::check_exception(), "java.lang.IllegalStateException: from C++");
}

TEST_CASE("Java exception: usable after its JNI frame is popped, what() on other threads", "[exception]")
{
	std::exception_ptr p;

	{
		jni::local_frame frame(16);

		try
		{
			throw_illegal_state("bad state");
		}
		catch (...)
		{
			p = std::current_exception();
		}
	}

	try
	{
		std::rethrow_exception(p);
	}
	catch (const jni::java_exception& e)
	{
		CHECK(e.instance_of<illegal_state_exception>());

		std::string what;
		std::thread([&] { what = e.what(); }).join();
		CHECK(what == "java.lang.IllegalStateException: bad state");
	}
}

TEST_CASE("Java exception: what() is fallback if toString() fails", "[exception]")
{
	CHECK_THROWS_WITH((test_class::call_static_method<"throwThrowingToString", void()>()), "unknown Java exception");
	CHECK_THROWS_WITH((test_class::call_static_method<"throwNullToString", void()>()), "unknown Java exception");
	CHECK_FALSE(jni::detail::env()->ExceptionCheck());
}

TEST_CASE("C++ exception is released when CppException is garbage collected", "[exception]")
{
	struct tracked_error : std::runtime_error
	{
		tracked_error(std::shared_ptr<int> t) : std::runtime_error("tracked"), token(std::move(t)) {}
		std::shared_ptr<int> token;
	};

	auto token = std::make_shared<int>(0);
	std::weak_ptr<int> released = token;

	{
		jni::local_frame frame(16);

		try
		{
			throw tracked_error(std::move(token));
		}
		catch (...)
		{
			auto e = jni::cpp_exception::new_object(std::current_exception());
			CHECK_THAT(std::string(e->call_method<"getMessage", jni::ref<jni::string>()>()), Catch::Matchers::EndsWith("tracked_error: tracked"));
		}
	}

	for (int i = 0; i < 100 && !released.expired(); ++i)
	{
		jni::object<"java/lang/System">::call_static_method<"gc", void()>();
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}

	CHECK(released.expired());
}

TEST_CASE("exception from constructor", "[exception]")
{
	using integer = jni::object<"java/lang/Integer">;
	CHECK_THROWS_WITH((jni::new_object<integer, void(jni::ref<jni::string>)>("not a number")), StartsWith("java.lang.NumberFormatException"));
}

TEST_CASE("throwable::set_pending", "[exception]")
{
	using runtime_exception = jni::object<"java/lang/RuntimeException", jni::throwable>;

	jni::new_object<runtime_exception, void(jni::ref<jni::string>)>("thrown from C++")->set_pending();

	REQUIRE(jni::detail::env()->ExceptionCheck());
	CHECK_THROWS_WITH(jni::detail::check_exception(), "java.lang.RuntimeException: thrown from C++");
	CHECK_FALSE(jni::detail::env()->ExceptionCheck());
}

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

TEST_CASE("detail::set_pending_exception(p, false): RuntimeException", "[exception]")
{
	SECTION("std::exception: message is type and what()")
	{
		jni::detail::set_pending_exception(std::make_exception_ptr(std::runtime_error("thrown from C++")), false);
		CHECK_THROWS_WITH(jni::detail::check_exception(), "java.lang.RuntimeException: std::runtime_error: thrown from C++");
	}

	SECTION("other exception: message is type name")
	{
		jni::detail::set_pending_exception(std::make_exception_ptr(custom_error()), false);
	#if __has_include(<cxxabi.h>)
		CHECK_THROWS_WITH(jni::detail::check_exception(), "java.lang.RuntimeException: (anonymous namespace)::custom_error");
	#else
		CHECK_THROWS_WITH(jni::detail::check_exception(), "java.lang.RuntimeException: unknown C++ exception");
	#endif
	}

	SECTION("native, but CppException not registered")
	{
		jclass cls = jni::detail::cpp_exception_class.exchange(nullptr);
		jni::detail::set_pending_exception(std::make_exception_ptr(std::runtime_error("thrown from C++")));
		jni::detail::cpp_exception_class = cls;

		CHECK_THROWS_WITH(jni::detail::check_exception(), "java.lang.RuntimeException: std::runtime_error: thrown from C++");
	}

#ifdef SCAPIX_JNI_STANDARD_UTF8
	SECTION("message is standard UTF-8")
	{
		const char* message = "U+1F600 \xF0\x9F\x98\x80";
		jni::detail::set_pending_exception(std::make_exception_ptr(std::runtime_error(message)), false);
		CHECK_THROWS_WITH(jni::detail::check_exception(), ContainsSubstring(message));
	}
#endif

	CHECK_FALSE(jni::detail::env()->ExceptionCheck());
}

TEST_CASE("detail::set_pending_exception(p): CppException, unwrapped by any check", "[exception]")
{
	// jni::error (without Java exception) is wrapped too
	jni::detail::set_pending_exception(std::make_exception_ptr(jni::error("JNI function failed")));

	jni::local_ref<jni::throwable> pending(jni::detail::env()->ExceptionOccurred());
	jni::detail::env()->ExceptionClear();

	REQUIRE(pending->is_instance_of<jni::cpp_exception>());

	std::string message = pending->call_method<"getMessage", jni::ref<jni::string>()>();
	CHECK(message == "scapix::jni::error: JNI function failed");

	pending->set_pending();
	CHECK_THROWS_WITH(jni::detail::check_exception(), "JNI function failed");
	CHECK_FALSE(jni::detail::env()->ExceptionCheck());
}

// On Android, on_load() describes and clears the exception.

#ifndef ANDROID

TEST_CASE("on_load: exception from init", "[exception]")
{
	SECTION("C++ exception: RuntimeException, even if CppException is registered")
	{
		CHECK(jni::on_load(jni::detail::jvm(), nullptr, [] { throw std::runtime_error("init failed"); }) == JNI_ERR);
		CHECK_THROWS_WITH(jni::detail::check_exception(), "java.lang.RuntimeException: std::runtime_error: init failed");
	}

	SECTION("Java exception: not wrapped")
	{
		CHECK(jni::on_load(jni::detail::jvm(), nullptr, [] { throw_illegal_state("init failed"); }) == JNI_ERR);
		CHECK_THROWS_WITH(jni::detail::check_exception(), "java.lang.IllegalStateException: init failed");
	}

	CHECK_FALSE(jni::detail::env()->ExceptionCheck());
}

#endif // ANDROID

TEST_CASE("class_::set_pending_new", "[exception]")
{
	jni::object<"java/lang/UnsupportedOperationException">::class_object()->set_pending_new("unsupported");
	CHECK_THROWS_WITH(jni::detail::check_exception(), "java.lang.UnsupportedOperationException: unsupported");
}
