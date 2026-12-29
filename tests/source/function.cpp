#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <type_traits>
#include <scapix/jni/java_exception.h>
#include <scapix/jni/native_method.h>
#include <scapix/jni/local_frame.h>
#include <scapix/jni/cpp_function.h>
#include <scapix/jni/generics.h>
#include <scapix/jni/string.h>

namespace jni = scapix::jni;

// tests/java/com/scapix/test/IntFunction.java
// tests/java/com/scapix/test/StringPredicate.java
// tests/java/com/scapix/test/Transform.java

namespace function_test {

using int_function = jni::functional_interface<"com/scapix/test/IntFunction", jint(jint)>;
using int_function_impl = jni::cpp_function_impl<"com/scapix/test/IntFunction", jint(jint), "call">;

using string_predicate = jni::functional_interface<"com/scapix/test/StringPredicate", jboolean(jni::string), "test">;
using string_predicate_impl = jni::cpp_function_impl<"com/scapix/test/StringPredicate", jboolean(jni::string), "test">;

// Transform<String>: String apply(String) is Object apply(Object) in JNI signature.

using string_transform = jni::functional_interface<"com/scapix/test/Transform", jni::erased<jni::string>(jni::erased<jni::string>), "apply">;
using string_transform_impl = jni::cpp_function_impl<"com/scapix/test/Transform", jni::erased<jni::string>(jni::erased<jni::string>), "apply">;

void register_natives()
{
	static const bool registered =
	(
		int_function_impl::native_methods::register_natives(),
		string_predicate_impl::native_methods::register_natives(),
		string_transform_impl::native_methods::register_natives(),
		true
	);
	(void)registered;
}

// Distinct C++ signature for the same Java interface.

enum class number : std::int32_t {};

struct add
{
	jint operator()(jint v) { return total += v; }
	jint total = 0;
};

TEST_CASE("function: C++ -> Java -> C++ unwraps std::function", "[function]")
{
	register_natives();

	std::function<jint(jint)> f = add{ 10 };
	auto j = jni::convert_jni<int_function>(f);

	CHECK(j->is_instance_of<int_function_impl>());
	CHECK(int_function::call_static_method<"apply", jint(int_function, jint)>(j, 1) == 11);

	auto g = jni::convert_cpp<std::function<jint(jint)>>(j);

	REQUIRE(g.target<add>());
	CHECK(g(1) == 12); // copy of the wrapped function, including its state
}

TEST_CASE("function: Java -> C++ -> Java unwraps Java object", "[function]")
{
	auto j = int_function::call_static_method<"twice", int_function()>();
	auto f = jni::convert_cpp<std::function<jint(jint)>>(j);

	CHECK(f(21) == 42);

	auto j2 = jni::convert_jni<int_function>(f);

	STATIC_CHECK(std::is_same_v<decltype(j2), jni::local_ref<int_function>>);
	CHECK(j2 == j);
}

TEST_CASE("function: different C++ signature is wrapped", "[function]")
{
	register_natives();

	std::function<jint(jint)> f = add{ 10 };
	auto j = jni::convert_jni<int_function>(f);

	auto g = jni::convert_cpp<std::function<jint(number)>>(j);

	CHECK(!g.target<add>());
	CHECK(g(number{ 1 }) == 11); // calls through Java
	CHECK(g(number{ 1 }) == 12);
}

TEST_CASE("function: different C++ signatures share Java class", "[function]")
{
	register_natives();

	struct add_number
	{
		jint operator()(number v) { return total += static_cast<jint>(v); }
		jint total = 0;
	};

	std::function<jint(jint)> f = add{ 10 };
	std::function<jint(number)> g = add_number{ 20 };

	auto jf = jni::convert_jni<int_function>(f);
	auto jg = jni::convert_jni<int_function>(g);

	CHECK(jf->is_instance_of<int_function_impl>());
	CHECK(jg->is_instance_of<int_function_impl>());

	CHECK(int_function::call_static_method<"apply", jint(int_function, jint)>(jf, 1) == 11);
	CHECK(int_function::call_static_method<"apply", jint(int_function, jint)>(jg, 1) == 21);

	auto g2 = jni::convert_cpp<std::function<jint(number)>>(jg);

	REQUIRE(g2.target<add_number>());
	CHECK(g2(number{ 1 }) == 22);
}

TEST_CASE("function: C++ function is released when Java object is garbage collected", "[function]")
{
	register_natives();

	auto token = std::make_shared<int>(0);
	std::weak_ptr<int> released = token;

	{
		jni::local_frame frame(16);

		std::function<jint(jint)> f = [token](jint v) { return v; };
		token.reset();

		CHECK(jni::convert_jni<int_function>(std::move(f)));
	}

	for (int i = 0; i < 100 && !released.expired(); ++i)
	{
		jni::object<"java/lang/System">::call_static_method<"gc", void()>();
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}

	CHECK(released.expired());
}

TEST_CASE("function: reference argument is passed as is, not converted", "[function]")
{
	register_natives();

	// Global: -Xcheck:jni rejects a local reference created outside the native method using it
	// ("Bad global or local ref passed to JNI"; JDK before 21.0.3 crashes instead: JDK-8318737).

	auto s = jni::string::new_string_utf("text").new_global();

	std::function<jboolean(jni::ref<jni::string>)> same = [&](jni::ref<jni::string> a) -> jboolean { return a == s; };
	auto j = jni::convert_jni<string_predicate>(same);

	CHECK(j->call(s) == JNI_TRUE);
}

TEST_CASE("function: generic Java interface, erased signature", "[function]")
{
	register_natives();

	SECTION("C++ -> Java")
	{
		std::function<std::string(std::string)> f = [](std::string s) { return s + "!"; };
		auto j = jni::convert_jni<string_transform>(f);
		CHECK(std::string(string_transform::call_static_method<"applyString", jni::string(string_transform, jni::string)>(j, "text")) == "text!");
	}

	SECTION("Java -> C++")
	{
		auto j = string_transform::call_static_method<"twice", string_transform()>();
		auto f = jni::convert_cpp<std::function<std::string(std::string)>>(j);
		CHECK(f("ab") == "abab");
	}
}

TEST_CASE("function: null", "[function]")
{
	CHECK(!jni::convert_jni<int_function>(std::function<jint(jint)>()));
	CHECK(!jni::convert_cpp<std::function<jint(jint)>>(jni::ref<int_function>()));
}

TEST_CASE("function: C++ function is destroyed if Java object creation fails", "[function]")
{
	// No Java class "com/scapix/test/MissingImpl": creation throws after the C++ peer is allocated.

	using missing_impl = jni::cpp_function_impl<"com/scapix/test/Missing", jint(jint), "call">;

	auto token = std::make_shared<int>();
	CHECK_THROWS_AS(missing_impl::new_object(std::function<jint(jint)>([token](jint v) { return v; })), jni::java_exception);
	CHECK(token.use_count() == 1);
}

} // namespace function_test
