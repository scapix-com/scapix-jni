#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>
#include <scapix/jni/ref.h>
#include <scapix/jni/string.h>
#include <scapix/jni/array.h>
#include <scapix/jni/compare.h>
#include <scapix/jni/convert.h>
#include <scapix/jni/local_frame.h>
#include <scapix/jni/monitor.h>
#include <scapix/jni/env.h>
#include <scapix/jni/error.h>
#include <scapix/jni/class_loader.h>
#include <scapix/jni/native_method.h>
#include <scapix/jni/weak_map.h>

#include "test_class.h"

using namespace test;

namespace test_ref {

using comparable = jni::object<"java/lang/Comparable">;
using char_sequence = jni::object<"java/lang/CharSequence">;
using string_builder = jni::object<"java/lang/StringBuilder", jni::object<>, comparable, char_sequence>;

template <int N>
using overload = std::integral_constant<int, N>;

// Declared, not defined: only overload resolution is tested.

overload<1> append(jni::ref<>);
overload<2> append(jni::ref<jni::string>);
overload<3> append(jni::ref<char_sequence>);
overload<4> append(jni::ref<jni::array<jchar>>);
overload<5> append(jint);

} // namespace test_ref

using namespace test_ref;

namespace {

jobjectRefType ref_type(jobject obj)
{
	return jni::detail::env()->GetObjectRefType(obj);
}

bool holds_lock(jni::ref<> obj)
{
	return jni::object<"java/lang/Thread">::call_static_method<"holdsLock", jboolean(jni::object<>)>(obj);
}

// True if there are no other references to the object.

template <typename T>
bool collected(const jni::weak_ref<T>& weak)
{
	for (int i = 0; i < 100 && weak.lock(); ++i)
	{
		jni::object<"java/lang/System">::call_static_method<"gc", void()>();
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}

	return !weak.lock();
}

// While alive, NewLocalRef() and NewGlobalRef() fail on this thread, without Java exception.

class fail_new_ref
{
public:

	fail_new_ref() : env(jni::detail::env()), saved(env->functions), failing(*saved)
	{
		failing.NewLocalRef = new_ref;
		failing.NewGlobalRef = new_ref;
		env->functions = &failing;
	}

	~fail_new_ref() { env->functions = saved; }

	fail_new_ref(const fail_new_ref&) = delete;
	fail_new_ref& operator = (const fail_new_ref&) = delete;

private:

	using functions = decltype(JNIEnv::functions);

	static jobject JNICALL new_ref(JNIEnv*, jobject) { return nullptr; }

	JNIEnv* env;
	functions saved;
	std::remove_const_t<std::remove_pointer_t<functions>> failing;

};

// While alive, counts calls of static Java methods returning int on this thread (like System.identityHashCode).

class count_static_int_calls
{
public:

	count_static_int_calls() : env(jni::detail::env()), counting(*env->functions)
	{
		saved = env->functions;
		calls = 0;
		counting.CallStaticIntMethodV = call;
		env->functions = &counting;
	}

	~count_static_int_calls() { env->functions = saved; }

	count_static_int_calls(const count_static_int_calls&) = delete;
	count_static_int_calls& operator = (const count_static_int_calls&) = delete;

	// Number of calls since the previous one.

	int count() { return std::exchange(calls, 0); }

private:

	using functions = decltype(JNIEnv::functions);

	static jint JNICALL call(JNIEnv* env, jclass cls, jmethodID id, va_list args)
	{
		++calls;
		return saved->CallStaticIntMethodV(env, cls, id, args);
	}

	inline static functions saved = nullptr;
	inline static int calls = 0;

	JNIEnv* env;
	std::remove_const_t<std::remove_pointer_t<functions>> counting;

};

// Ownership is a part of the static type.

using string_ref = jni::ref<jni::string>;
using local_string = jni::local_ref<jni::string>;
using global_string = jni::global_ref<jni::string>;
using weak_string = jni::weak_ref<jni::string>;

static_assert(std::is_trivially_copyable_v<string_ref> && std::is_trivially_destructible_v<string_ref>);
static_assert(sizeof(string_ref) == sizeof(jobject) && sizeof(local_string) == sizeof(jobject) && sizeof(weak_string) == sizeof(jobject));

// Owners are move-only.

template <typename T>
constexpr bool move_only =
	std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T> &&
	!std::is_copy_constructible_v<T> && !std::is_copy_assignable_v<T>;

static_assert(move_only<local_string> && move_only<global_string> && move_only<weak_string>);

// Owner converts to ref (borrow), new references are explicit.

static_assert(std::is_convertible_v<local_string, string_ref> && std::is_convertible_v<global_string&, string_ref>);
static_assert(!std::is_convertible_v<string_ref, local_string> && !std::is_constructible_v<local_string, string_ref>);
static_assert(!std::is_convertible_v<local_string&, global_string> && !std::is_constructible_v<global_string, local_string>);
static_assert(!std::is_constructible_v<weak_string, local_string&> && !std::is_constructible_v<weak_string, string_ref>);
static_assert(!std::is_constructible_v<string_ref, weak_string&> && !std::is_constructible_v<bool, weak_string&>);

// C++ value converts to owner of a new Java object. weak_ref would not keep it alive.

static_assert(std::is_convertible_v<std::string, local_string> && std::is_convertible_v<const char*, local_string>);
static_assert(std::is_convertible_v<std::string, global_string> && std::is_convertible_v<const char*, global_string>);
static_assert(!std::is_constructible_v<weak_string, std::string> && !std::is_constructible_v<weak_string, const char*>);
static_assert(!std::is_constructible_v<local_string, int> && !std::is_constructible_v<global_string, int>);

// Raw JNI reference: ownership is taken explicitly.

static_assert(!std::is_convertible_v<jstring, local_string> && !std::is_convertible_v<jstring, global_string>);

// Conversion to base class, not to derived class.

static_assert(std::is_convertible_v<string_ref, jni::ref<>> && !std::is_constructible_v<string_ref, jni::ref<>>);
static_assert(std::is_convertible_v<local_string&, jni::ref<>> && !std::is_constructible_v<string_ref, jni::local_ref<>&>);
static_assert(std::is_convertible_v<local_string, jni::local_ref<>> && !std::is_constructible_v<local_string, jni::local_ref<>>);
static_assert(std::is_convertible_v<global_string, jni::global_ref<>> && !std::is_constructible_v<global_string, jni::global_ref<>>);
static_assert(std::is_convertible_v<weak_string, jni::weak_ref<>> && !std::is_constructible_v<weak_string, jni::weak_ref<>>);

// Assignment to ref borrows from named owner. From temporary, it would always dangle.

static_assert(std::is_assignable_v<string_ref&, local_string&> && std::is_assignable_v<jni::ref<>&, global_string&>);
static_assert(!std::is_assignable_v<string_ref&, local_string> && !std::is_assignable_v<string_ref&, std::string>);

// Owner can't be bound to ref& and reseated.

static_assert(!std::is_convertible_v<local_string&, string_ref&> && !std::is_convertible_v<local_string&, const string_ref&>);

// Neither can ref of derived class: it could be reseated to an object of another class. const ref& is bound to a copy.

static_assert(!std::is_convertible_v<string_ref&, jni::ref<>&> && std::is_convertible_v<string_ref&, const jni::ref<>&>);

// Containers of ref made from Java array or collection would dangle: use local_ref (see convert.cpp).

int overloaded(jni::ref<jni::string>) { return 1; }
int overloaded(jni::ref<>) { return 2; }

template <typename T>
std::size_t element_size(jni::ref<jni::array<T>>) { return sizeof(T); }

// Overload resolution prefers exactly the same class. Unlike Java, it does not prefer the most specific class.

template <int N, typename Arg>
constexpr bool appends = requires { requires decltype(append(std::declval<Arg>()))::value == N; };

template <typename Arg>
constexpr bool ambiguous = !requires { append(std::declval<Arg>()); };

static_assert(appends<2, string_ref> && appends<2, local_string> && appends<2, global_string&> && appends<2, std::string> && appends<2, const char*>);
static_assert(appends<3, jni::ref<char_sequence>> && appends<3, jni::local_ref<char_sequence>>);
static_assert(appends<4, jni::local_ref<jni::array<jchar>>> && appends<1, jni::local_ref<jni::array<jint>>>);
static_assert(appends<5, int> && appends<1, jni::local_ref<comparable>>);
static_assert(ambiguous<jni::ref<string_builder>> && ambiguous<jni::local_ref<string_builder>> && ambiguous<jni::global_ref<string_builder>&>);

// Size: one pointer.

template <typename T>
constexpr bool one_pointer =
	sizeof(jni::ref<T>) == sizeof(jobject) && sizeof(jni::local_ref<T>) == sizeof(jobject) && sizeof(jni::global_ref<T>) == sizeof(jobject) &&
	std::is_trivially_copyable_v<jni::ref<T>> && std::is_trivially_destructible_v<jni::ref<T>> && move_only<jni::local_ref<T>>;

static_assert(one_pointer<jni::object<>> && one_pointer<string_builder> && one_pointer<jni::array<jint>> && one_pointer<jni::array<string_builder>>);

} // namespace

TEST_CASE("ref, local_ref, global_ref", "[ref]")
{
	auto local = jni::string::new_string_utf("abc");
	static_assert(std::is_same_v<decltype(local), local_string>);
	REQUIRE(local);
	CHECK(ref_type(local.handle()) == JNILocalRefType);

	SECTION("ref borrows")
	{
		string_ref r = local;
		jni::ref<> base = r;
		CHECK(r.handle() == local.handle());
		CHECK(base.handle() == local.handle());

		auto global = local.new_global();
		r = global;
		CHECK(r.handle() == global.handle());

		r = nullptr;
		CHECK_FALSE(r);
		CHECK(local);
	}

	SECTION("new_local(), new_global()")
	{
		auto check = [&](const auto& from)
		{
			auto l = from.new_local();
			auto g = from.new_global();

			static_assert(std::is_same_v<decltype(l), local_string>);
			static_assert(std::is_same_v<decltype(g), global_string>);

			CHECK(ref_type(l.handle()) == JNILocalRefType);
			CHECK(ref_type(g.handle()) == JNIGlobalRefType);
			CHECK(l.handle() != from.handle());
			CHECK(g.handle() != from.handle());
			CHECK(l == from);
			CHECK(g == from);
		};

		check(local);
		check(jni::ref(local));
		check(local.new_global());
	}

	SECTION("new references of null are null")
	{
		CHECK_FALSE(string_ref().new_local());
		CHECK_FALSE(string_ref().new_global());
		CHECK_FALSE(string_ref().new_weak().lock());
		CHECK_FALSE(global_string().new_local());
		CHECK_FALSE(weak_string().lock());
		CHECK_FALSE(jni::detail::env()->ExceptionCheck());
	}

	SECTION("move, also to base class")
	{
		const jstring handle = local.handle();

		local_string moved = std::move(local);
		CHECK_FALSE(local);
		CHECK(moved.handle() == handle);

		jni::local_ref<> base = std::move(moved);
		CHECK_FALSE(moved);
		CHECK(base.handle() == handle);

		// Deleted when assigned.

		auto weak = base.new_weak();
		base = jni::string::new_string_utf("x");
		CHECK(collected(weak));
	}

	SECTION("release: owned by local frame")
	{
		const jstring handle = local.handle();

		string_ref r = local.release();
		CHECK_FALSE(local);
		CHECK(r.handle() == handle);
		CHECK(ref_type(r.handle()) == JNILocalRefType);
	}

	SECTION("owner converts to C++ type, like ref")
	{
		const auto global = local.new_global();
		std::string l = local;
		std::string g = global;
		CHECK(l == "abc");
		CHECK(g == "abc");

		static_assert(!std::is_convertible_v<local_string, int>);
		static_assert(!std::is_convertible_v<weak_string, std::string>);
	}

	SECTION("reset, swap")
	{
		local_string other;
		std::swap(local, other);
		CHECK_FALSE(local);
		CHECK(other);

		other.reset();
		CHECK_FALSE(other);
	}
}

TEST_CASE("ref: overload resolution and deduction with owners", "[ref]")
{
	auto local = jni::string::new_string_utf("abc");
	auto global = local.new_global();
	auto array = jni::array<jshort>::new_array(1);

	CHECK(overloaded(jni::string::new_string_utf("x")) == 1);
	CHECK(overloaded(local) == 1);
	CHECK(overloaded(global) == 1);
	CHECK(overloaded(jni::ref<>(local)) == 2);

	CHECK(element_size(jni::array<jint>::new_array(1)) == sizeof(jint));
	CHECK(element_size(array) == sizeof(jshort));
}

TEST_CASE("ref of class with several base classes", "[ref]")
{
	auto local = jni::new_object<string_builder, void()>();
	auto other = jni::new_object<string_builder, void()>();
	const jobject handle = local.handle();

	jni::ref<string_builder> r = local;
	CHECK(r.handle() == handle);

	SECTION("every base class refers to the same object")
	{
		CHECK(jni::ref<>(r).handle() == handle);
		CHECK(jni::ref<comparable>(r).handle() == handle);
		CHECK(jni::ref<char_sequence>(r).handle() == handle);
		CHECK(jni::ref<char_sequence>(local).handle() == handle);
	}

	SECTION("assignment")
	{
		jni::ref<> object;
		jni::ref<char_sequence> sequence;

		object = r;
		CHECK(object.handle() == handle);
		object = other;
		CHECK(object.handle() == other.handle());
		object = nullptr;
		CHECK_FALSE(object);

		sequence = r;
		CHECK(sequence.handle() == handle);
		sequence = other;
		CHECK(sequence.handle() == other.handle());

		r = other;
		CHECK(r.handle() == other.handle());
		CHECK(jni::ref<comparable>(r).handle() == other.handle());
		CHECK(jni::ref<char_sequence>(r).handle() == other.handle());
	}

	SECTION("argument and result of Java method")
	{
		CHECK(r->call_method<"append", string_builder(jint)>(12) == r);
		CHECK(other->call_method<"append", string_builder(char_sequence)>(r) == other);

		std::string text = other->call_method<"toString", jni::string()>();
		CHECK(text == "12");
	}

	SECTION("release, swap, move to base class")
	{
		std::swap(local, other);
		CHECK(other.handle() == handle);
		CHECK(jni::ref<char_sequence>(other).handle() == handle);

		jni::local_ref<char_sequence> sequence = std::move(other);
		CHECK_FALSE(other);
		CHECK_FALSE(jni::ref<char_sequence>(other));
		CHECK(sequence.handle() == handle);

		auto released = local.release();
		static_assert(std::is_same_v<decltype(released), jni::ref<string_builder>>);
		CHECK_FALSE(local);
		CHECK_FALSE(jni::ref<char_sequence>(local));
		CHECK(ref_type(jni::ref<char_sequence>(released).handle()) == JNILocalRefType);
	}
}

TEST_CASE("ref: owned or borrowed result", "[ref]")
{
	auto local = jni::string::new_string_utf("abc");
	string_ref def = local;

	for (bool c : { false, true })
	{
		// owned

		auto owned = c ? jni::string::new_string_utf("abc") : def.new_local();
		static_assert(std::is_same_v<decltype(owned), local_string>);
		CHECK(owned->length() == 3);

		// borrowed: new reference is owned by the local frame

		auto borrowed = c ? jni::string::new_string_utf("abc").release() : def;
		static_assert(std::is_same_v<decltype(borrowed), string_ref>);
		CHECK(borrowed->length() == 3);

		auto name = [&]
		{
			if (c)
				return jni::string::new_string_utf("abc").release();

			return def;
		};

		CHECK(name()->length() == 3);

		// named owner

		auto either = c ? jni::ref(local) : def;
		CHECK(either.handle() == local.handle());
	}
}

TEST_CASE("ref parameter accepts C++ value", "[ref]")
{
	auto length = [](jni::ref<jni::string> s) { return s->length(); };

	CHECK(length(std::string("abcd")) == 4);
	CHECK(length("ab") == 2);
	CHECK(overloaded(std::string("x")) == 1);

	// New Java object is deleted after the call.

	auto weak = [](jni::ref<jni::string> s) { CHECK(ref_type(s.handle()) == JNILocalRefType); return s.new_weak(); }(std::string("x"));
	CHECK(collected(weak));
}

TEST_CASE("local_ref and global_ref own C++ value converted to Java", "[ref]")
{
	auto text = []() -> local_string { return "abc"; };

	local_string local = text();
	CHECK(ref_type(local.handle()) == JNILocalRefType);
	CHECK(jni::convert_cpp<std::string>(local) == "abc");

	local = std::string("abcd");
	CHECK(ref_type(local.handle()) == JNILocalRefType);
	CHECK(jni::convert_cpp<std::string>(local) == "abcd");

	jni::local_ref<jni::array<jint>> numbers = std::vector<int>{ 1, 2, 3 };
	CHECK(jni::convert_cpp<std::vector<int>>(numbers) == std::vector<int>{ 1, 2, 3 });

	global_string global = "xyz";
	CHECK(ref_type(global.handle()) == JNIGlobalRefType);
	CHECK(jni::convert_cpp<std::string>(global) == "xyz");

	// No other reference is left: neither local reference used to create global_ref.

	auto weak = global.new_weak();
	CHECK_FALSE(weak.expired());
	global.reset();
	CHECK(collected(weak));

	std::map<global_string, int> map;
	map.emplace("b", 2);
	map.emplace("a", 1);
	CHECK(map.find(local_string("b"))->second == 2);
	CHECK(map.begin()->second == 1);
}

TEST_CASE("weak_ref", "[ref]")
{
	auto obj = jni::new_object<jni::object<"java/util/ArrayList">, void()>();
	jni::weak_ref<> weak = obj.new_weak(); // moved to base class

	{
		auto locked = weak.lock();
		static_assert(std::is_same_v<decltype(locked), jni::local_ref<>>);
		REQUIRE(locked);
		CHECK(locked == obj);
	}

	// Does not keep the object alive.

	obj.reset();
	CHECK(collected(weak));

	auto other = jni::string::new_string_utf("x");
	weak = other.new_weak();
	CHECK(weak.lock() == other);
}

TEST_CASE("weak_ref: lock_global()", "[ref]")
{
	auto obj = jni::string::new_string_utf("x");
	auto weak = obj.new_weak();

	auto locked = weak.lock_global();
	static_assert(std::is_same_v<decltype(locked), global_string>);
	CHECK(ref_type(locked.handle()) == JNIGlobalRefType);
	CHECK(locked == obj);

	locked.reset();
	obj.reset();
	REQUIRE(collected(weak));
	CHECK_FALSE(weak.lock_global());
	CHECK_FALSE(weak_string().lock_global());
}

TEST_CASE("weak_ref: expired(), refers_to()", "[ref]")
{
	auto obj = jni::string::new_string_utf("same");
	auto other = jni::string::new_string_utf("same");
	auto weak = obj.new_weak();

	CHECK_FALSE(weak.expired());
	CHECK(weak.refers_to(obj));
	CHECK_FALSE(weak.refers_to(other)); // identity
	CHECK_FALSE(weak.refers_to(nullptr));

	obj.reset();
	REQUIRE(collected(weak));
	CHECK(weak.expired());
	CHECK_FALSE(weak.refers_to(other));
	CHECK(weak.refers_to(nullptr));

	CHECK(weak_string().expired());
	CHECK(weak_string().refers_to(nullptr));
}

// Not reported as garbage collected.

TEST_CASE("weak_ref: lock throws if JNI fails", "[ref]")
{
	auto obj = jni::string::new_string_utf("x");
	auto weak = obj.new_weak();

	{
		fail_new_ref fail;

		CHECK_THROWS_AS(weak.lock(), jni::error);
		CHECK_THROWS_AS(weak.lock_global(), jni::error);
		CHECK_FALSE(weak_string().lock());
	}

	CHECK(weak.lock() == obj);

	obj.reset();
	REQUIRE(collected(weak));

	fail_new_ref fail;

	CHECK_FALSE(weak.lock());
	CHECK_FALSE(weak.lock_global());
}

TEST_CASE("ref equality is identity", "[ref]")
{
	auto a = jni::string::new_string_utf("same");
	auto b = jni::string::new_string_utf("same");

	CHECK(a == a);
	CHECK_FALSE(a == b);
	CHECK(jni::ref_value_equal<jni::string>()(a, b));
	CHECK(jni::ref_value_hash<jni::string>()(a) == jni::ref_value_hash<jni::string>()(b));
	CHECK(jni::local_ref<jni::string>() == jni::local_ref<jni::string>());
}

TEST_CASE("ref in std::map (Comparable)", "[ref][compare]")
{
	std::map<jni::global_ref<jni::string>, int> map;

	map.emplace(jni::string::new_string_utf("b").new_global(), 2);
	map.emplace(jni::string::new_string_utf("c").new_global(), 3);
	map.emplace(jni::string::new_string_utf("a").new_global(), 1);
	map.emplace(jni::string::new_string_utf("a").new_global(), 4); // duplicate by value

	REQUIRE(map.size() == 3);
	CHECK(std::string(map.begin()->first) == "a");
	CHECK(map.find(jni::string::new_string_utf("c"))->second == 3);
}

TEST_CASE("ref in std::unordered_map", "[ref][compare]")
{
	SECTION("identity")
	{
		std::unordered_map<jni::global_ref<jni::string>, int> map;
		auto key = jni::string::new_string_utf("key");
		map.emplace(key.new_global(), 1);
		map.emplace(jni::string::new_string_utf("key").new_global(), 2);

		CHECK(map.size() == 2);
		CHECK(map.find(key)->second == 1);
		CHECK(map.find(jni::string::new_string_utf("key")) == map.end());
	}

	SECTION("value")
	{
		std::unordered_map<jni::global_ref<jni::string>, int, jni::ref_value_hash<jni::string>, jni::ref_value_equal<jni::string>> map;
		map.emplace(jni::string::new_string_utf("key").new_global(), 1);
		map.emplace(jni::string::new_string_utf("key").new_global(), 2);

		CHECK(map.size() == 1);
		CHECK(map.find(jni::string::new_string_utf("key"))->second == 1);
	}
}

// weak_ref is not a key.

static_assert(!std::is_invocable_v<std::hash<weak_string>, const weak_string&>);

// weak_map

using weak_string_map = jni::weak_map<jni::string, std::unique_ptr<int>>;

static_assert(std::is_move_constructible_v<weak_string_map> && std::is_move_assignable_v<weak_string_map>);
static_assert(!std::is_copy_constructible_v<weak_string_map> && !std::is_copy_assignable_v<weak_string_map>);

TEST_CASE("weak_map", "[ref][compare]")
{
	weak_string_map map;
	const auto& const_map = map;

	auto a = jni::string::new_string_utf("same");
	auto b = jni::string::new_string_utf("same");

	CHECK(map.size() == 0);
	CHECK_FALSE(map.find(a));
	CHECK_FALSE(map.erase(a));

	auto [value, inserted] = map.try_emplace(a, std::make_unique<int>(1));
	CHECK(inserted);
	CHECK(*value == 1);

	auto unused = std::make_unique<int>(2);
	auto [value2, inserted2] = map.try_emplace(a.new_global(), std::move(unused));
	CHECK_FALSE(inserted2);
	CHECK(&value2 == &value);
	CHECK(unused); // not moved

	CHECK_FALSE(map.find(b)); // identity
	CHECK(map.try_emplace(b).second); // V()
	CHECK_FALSE(*map.find(b));

	CHECK(map.size() == 2);
	CHECK(map.find(a) == &value);
	CHECK(const_map.find(string_ref(a)) == &value);
	CHECK_FALSE(map.find(nullptr));

	auto moved = std::move(map);
	CHECK(moved.find(a) == &value);

	CHECK(moved.purge() == 0);
	CHECK(moved.erase(b));
	CHECK_FALSE(moved.find(b));
	CHECK(moved.size() == 1);

	auto weak = a.new_weak();
	a.reset();
	REQUIRE(collected(weak));

	CHECK(moved.size() == 1);
	CHECK(moved.purge() == 1);
	CHECK(moved.size() == 0);
}

TEST_CASE("weak_map: identity hash is calculated once", "[ref][compare]")
{
	weak_string_map map;

	auto a = jni::string::new_string_utf("a");
	auto b = jni::string::new_string_utf("b");

	count_static_int_calls calls;

	CHECK(map.try_emplace(a).second);
	CHECK(calls.count() == 1);

	CHECK_FALSE(map.try_emplace(a).second);
	CHECK(calls.count() == 1);

	CHECK(map.find(a));
	CHECK(calls.count() == 1);

	CHECK_FALSE(map.erase(b));
	CHECK(calls.count() == 1);

	CHECK(map.erase(a));
	CHECK(calls.count() == 1);
}

TEST_CASE("weak_map: values of garbage collected objects are destroyed", "[ref][compare]")
{
	constexpr int size = 1000;
	constexpr int live_step = 100;

	auto counter = std::make_shared<int>();
	jni::weak_map<jni::string, std::pair<int, std::shared_ptr<int>>> map;

	std::vector<global_string> live;
	std::vector<const void*> live_values;
	std::size_t max_size = 0;

	for (int i = 0; i < size; ++i)
	{
		auto key = jni::string::new_string_utf("key");
		auto [value, inserted] = map.try_emplace(key, i, counter);
		REQUIRE(inserted);

		if (i % live_step == 0)
		{
			live.push_back(key.new_global());
			live_values.push_back(&value);
		}
		else
		{
			auto weak = key.new_weak();
			key.reset();

			// Garbage collected before the map is full.

			if (i % 32 == 31)
				REQUIRE(collected(weak));
		}

		max_size = (std::max)(max_size, map.size());
	}

	// Without calling purge().

	CHECK(max_size <= 128);
	CHECK(counter.use_count() == static_cast<long>(map.size()) + 1);

	for (std::size_t i = 0; i < live.size(); ++i)
	{
		auto value = map.find(live[i]);
		REQUIRE(value);
		CHECK(value == live_values[i]); // reference is valid while the object is alive
		CHECK(value->first == static_cast<int>(i) * live_step);
	}
}

TEST_CASE("local_frame", "[ref]")
{
	SECTION("pop")
	{
		jni::local_frame frame(4);
		CHECK(frame);

		for (int i = 0; i < 100; ++i)
			(void)jni::string::new_string_utf("in frame").release(); // freed by frame

		frame.pop();
		CHECK_FALSE(frame);

		frame.pop(); // second pop is a no-op
		CHECK_FALSE(frame);
	}

	SECTION("pop with result")
	{
		jni::local_ref<jni::string> result;

		{
			jni::local_frame frame(4);
			result = frame.pop(jni::string::new_string_utf("result"));
			CHECK_FALSE(frame);
		}

		REQUIRE(result);
		CHECK(std::string(result) == "result");
	}
}

TEST_CASE("monitor", "[ref]")
{
	auto obj = jni::new_object<jni::object<>, void()>();
	CHECK_FALSE(holds_lock(obj));

	{
		jni::monitor m(obj);
		CHECK(m);
		CHECK(holds_lock(obj));

		jni::monitor m2 = std::move(m);
		CHECK_FALSE(m);
		CHECK(holds_lock(obj));
	}

	CHECK_FALSE(holds_lock(obj));

	// Named owner is borrowed, moved owner is taken over.

	{
		jni::monitor borrowed(obj);
		static_assert(std::is_same_v<decltype(borrowed), jni::monitor<jni::ref<>>>);
		CHECK(obj);
	}

	{
		jni::monitor owned(obj.new_local());
		static_assert(std::is_same_v<decltype(owned), jni::monitor<jni::local_ref<>>>);
		CHECK(holds_lock(obj));
		CHECK(owned.get() == obj);

		owned.reset();
		CHECK_FALSE(owned);
		CHECK_FALSE(holds_lock(obj));
	}
}

TEST_CASE("native thread is attached automatically", "[thread]")
{
	std::string result;
	bool app_class_found = false;
	bool attached = false;

	std::thread([&]
	{
		auto s = jni::convert_jni<jni::string>(std::string("from thread"));
		result = s;

		attached = jni::get_env() == JNI_OK;

#ifdef SCAPIX_JNI_CACHE_CLASS_LOADER
		// FindClass() from native thread uses system class loader,
		// cached class loader must find application classes as well.
		app_class_found = bool(jni::class_loader::find_class("com.scapix.test.TestClass"));
#else
		app_class_found = true;
#endif
	}).join();

	CHECK(result == "from thread");
	CHECK(attached);
	CHECK(app_class_found);
}

TEST_CASE("native thread attached by us is detached on exit", "[thread]")
{
	using java_lang_thread = jni::object<"java/lang/Thread">;

	jni::global_ref<java_lang_thread> java_thread;
	bool owned = false;

	std::thread([&]
	{
		java_thread = java_lang_thread::call_static_method<"currentThread", java_lang_thread()>().new_global();
		owned = jni::detail::attached;
	}).join();

	REQUIRE(java_thread);
	CHECK(owned);
	CHECK_FALSE(java_thread->call_method<"isAlive", jboolean()>());
}

TEST_CASE("native thread attached by other code is not taken over", "[thread]")
{
	jint attach_result = JNI_ERR;
	jint detach_result = JNI_ERR;
	bool owned = true;
	bool still_attached = false;

	std::thread([&]
	{
		JNIEnv* env = nullptr;

		if (jni::detail::jvm()->AttachCurrentThread(jni::detail::env_addr{ &env }, nullptr) != JNI_OK)
			return;

		attach_result = jni::attach_current_thread();
		owned = jni::detail::attached;
		detach_result = jni::detach_current_thread();
		still_attached = jni::get_env() == JNI_OK;

		jni::detail::jvm()->DetachCurrentThread();
	}).join();

	CHECK(attach_result == JNI_OK);
	CHECK_FALSE(owned);
	CHECK(detach_result == JNI_OK);
	CHECK(still_attached);
}

namespace {

// tests/java/com/scapix/test/DetachTest.java

using detach_test = jni::object<"com/scapix/test/DetachTest">;

bool uncaught_handled = false;
bool env_kept = false;

void handled(jni::ref<jni::class_>) { uncaught_handled = true; }

jint detach(jni::ref<jni::class_>)
{
	jint r = jni::detach_current_thread();
	env_kept = jni::detail::env_ptr != nullptr;
	return r;
}

using detach_test_natives = jni::native_methods<detach_test::class_name, jni::native_method("handled", &handled), jni::native_method("detach", &detach)>;

} // namespace

TEST_CASE("native thread detached by us has no stale JNIEnv after native method called by uncaught exception handler", "[thread]")
{
	detach_test_natives::register_natives();

	jint detach_result = JNI_ERR;
	bool stale = true;

	std::thread([&]
	{
		if (jni::attach_current_thread() != JNI_OK)
			return;

		detach_test::call_static_method<"installUncaughtHandler", void()>();

		// pending exception: DetachCurrentThread() runs the uncaught exception handler
		JNIEnv* env = jni::detail::env();
		env->ThrowNew(env->FindClass("java/lang/RuntimeException"), "uncaught");

		detach_result = jni::detach_current_thread();
		stale = jni::detail::env_ptr != nullptr;
	}).join();

	CHECK(detach_result == JNI_OK);
	CHECK(uncaught_handled);
	CHECK_FALSE(stale);
}

// Android (ART) aborts on DetachCurrentThread() with Java frames on the stack.

#ifndef __ANDROID__

TEST_CASE("native thread attached by us stays attached and is detached on exit if detach fails", "[thread]")
{
	using java_lang_thread = jni::object<"java/lang/Thread">;

	detach_test_natives::register_natives();

	jni::global_ref<java_lang_thread> java_thread;
	jint detach_result = JNI_OK;
	bool owned = false;

	std::thread([&]
	{
		if (jni::attach_current_thread() != JNI_OK)
			return;

		java_thread = java_lang_thread::call_static_method<"currentThread", java_lang_thread()>().new_global();
		detach_result = detach_test::call_static_method<"callDetach", jint()>();
		owned = jni::detail::attached;
	}).join();

	CHECK(detach_result == JNI_ERR);
	CHECK(env_kept);
	CHECK(owned);
	REQUIRE(java_thread);
	CHECK_FALSE(java_thread->call_method<"isAlive", jboolean()>());
}

#endif
