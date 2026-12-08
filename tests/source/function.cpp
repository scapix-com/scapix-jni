#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <scapix/jni/java_exception.h>
#include <scapix/jni/native_method.h>
#include <scapix/jni/cpp_function.h>

namespace jni = scapix::jni;

// tests/java/com/scapix/test/IntFunction.java

namespace function_test {

using int_function = jni::functional_interface<"com/scapix/test/IntFunction", jint(jint)>;
using int_function_impl = jni::cpp_function_impl<"com/scapix/test/IntFunction", jint(jint), "call">;

void register_natives()
{
	static const bool registered = (int_function_impl::native_methods::register_natives(), true);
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
	auto j = jni::convert_jni<jni::ref<int_function>>(f);

	CHECK(j->is_instance_of<int_function_impl>());
	CHECK(int_function::call_static_method<"apply", jint(jni::ref<int_function>, jint)>(j, 1) == 11);

	auto g = jni::convert_cpp<std::function<jint(jint)>>(j);

	REQUIRE(g.target<add>());
	CHECK(g(1) == 12); // copy of the wrapped function, including its state
}

TEST_CASE("function: Java -> C++ -> Java unwraps Java object", "[function]")
{
	auto j = int_function::call_static_method<"twice", jni::ref<int_function>()>();
	auto f = jni::convert_cpp<std::function<jint(jint)>>(j);

	CHECK(f(21) == 42);

	auto j2 = jni::convert_jni<jni::ref<int_function>>(f);

	CHECK(j2 == j);
	CHECK(j2.get_scope() == jni::scope::local);
}

TEST_CASE("function: different C++ signature is wrapped", "[function]")
{
	register_natives();

	std::function<jint(jint)> f = add{ 10 };
	auto j = jni::convert_jni<jni::ref<int_function>>(f);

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

	auto jf = jni::convert_jni<jni::ref<int_function>>(f);
	auto jg = jni::convert_jni<jni::ref<int_function>>(g);

	CHECK(jf->is_instance_of<int_function_impl>());
	CHECK(jg->is_instance_of<int_function_impl>());

	CHECK(int_function::call_static_method<"apply", jint(jni::ref<int_function>, jint)>(jf, 1) == 11);
	CHECK(int_function::call_static_method<"apply", jint(jni::ref<int_function>, jint)>(jg, 1) == 21);

	auto g2 = jni::convert_cpp<std::function<jint(number)>>(jg);

	REQUIRE(g2.target<add_number>());
	CHECK(g2(number{ 1 }) == 22);
}

TEST_CASE("function: null", "[function]")
{
	CHECK(!jni::convert_jni<jni::ref<int_function>>(std::function<jint(jint)>()));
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
