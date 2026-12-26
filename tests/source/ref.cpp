#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <scapix/jni/ref.h>
#include <scapix/jni/string.h>
#include <scapix/jni/compare.h>
#include <scapix/jni/convert.h>
#include <scapix/jni/local_frame.h>
#include <scapix/jni/monitor.h>
#include <scapix/jni/env.h>
#include <scapix/jni/class_loader.h>
#include <scapix/jni/native_method.h>

#include "test_class.h"

using namespace test;

namespace {

jobjectRefType ref_type(jobject obj)
{
	return jni::detail::env()->GetObjectRefType(obj);
}

bool holds_lock(jni::ref<> obj)
{
	return jni::object<"java/lang/Thread">::call_static_method<"holdsLock", jboolean(jni::object<>)>(obj);
}

} // namespace

TEST_CASE("ref scopes", "[ref]")
{
	jni::local_ref<jni::string> local = jni::string::new_string_utf("abc");
	REQUIRE(local);
	CHECK(local.get_scope() == jni::scope::local);
	CHECK(ref_type(local.handle()) == JNILocalRefType);

	SECTION("global_ref")
	{
		jni::global_ref<jni::string> global = local;
		CHECK(global.get_scope() == jni::scope::global);
		CHECK(ref_type(global.handle()) == JNIGlobalRefType);
		CHECK(global == local);
		CHECK(global.handle() != local.handle());
	}

	SECTION("weak_ref")
	{
		jni::weak_ref<jni::string> weak = local;
		CHECK(ref_type(weak.handle()) == JNIWeakGlobalRefType);
		CHECK(weak == local);
	}

	SECTION("generic ref copy does not own")
	{
		jni::ref<jni::string> r = local;
		CHECK(r.get_scope() == jni::scope::generic);
		CHECK(r.handle() == local.handle());
	}

	SECTION("generic ref move takes ownership")
	{
		auto handle = local.handle();
		jni::ref<jni::string> r = std::move(local);
		CHECK_FALSE(local);
		CHECK(r.get_scope() == jni::scope::local);
		CHECK(r.handle() == handle);
	}

	SECTION("move between scopes creates new ref")
	{
		// source keeps (and later deletes) its local ref
		jni::global_ref<jni::string> global = std::move(local);
		CHECK(ref_type(global.handle()) == JNIGlobalRefType);
		CHECK(global == local);
	}

	SECTION("conversion to base")
	{
		jni::local_ref<> obj = local;
		CHECK(obj == local);
	}

	SECTION("owning reference converts to C++ type, like ref")
	{
		const jni::global_ref<jni::string> global = local;
		std::string l = local;
		std::string g = global;
		CHECK(l == "abc");
		CHECK(g == "abc");

		static_assert(!std::is_convertible_v<jni::local_ref<jni::string>, int>);
		static_assert(!std::is_convertible_v<jni::weak_ref<jni::string>, std::string>);
	}

	SECTION("reset, release, swap")
	{
		jni::local_ref<jni::string> other;
		swap(local, other);
		CHECK_FALSE(local);
		CHECK(other);

		other.reset();
		CHECK_FALSE(other);

		auto r = jni::string::new_string_utf("x");
		jstring h = r.release();
		CHECK_FALSE(r);
		jni::detail::env()->DeleteLocalRef(h);
	}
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

	map.emplace(jni::string::new_string_utf("b"), 2);
	map.emplace(jni::string::new_string_utf("c"), 3);
	map.emplace(jni::string::new_string_utf("a"), 1);
	map.emplace(jni::string::new_string_utf("a"), 4); // duplicate by value

	REQUIRE(map.size() == 3);
	CHECK(std::string(jni::ref<jni::string>(map.begin()->first)) == "a");
	CHECK(map.find(jni::string::new_string_utf("c"))->second == 3);
}

TEST_CASE("ref in std::unordered_map", "[ref][compare]")
{
	SECTION("identity")
	{
		std::unordered_map<jni::global_ref<jni::string>, int> map;
		auto key = jni::string::new_string_utf("key");
		map.emplace(key, 1);
		map.emplace(jni::string::new_string_utf("key"), 2);

		CHECK(map.size() == 2);
		CHECK(map.find(key)->second == 1);
		CHECK(map.find(jni::string::new_string_utf("key")) == map.end());
	}

	SECTION("value")
	{
		std::unordered_map<jni::global_ref<jni::string>, int, jni::ref_value_hash<jni::string>, jni::ref_value_equal<jni::string>> map;
		map.emplace(jni::string::new_string_utf("key"), 1);
		map.emplace(jni::string::new_string_utf("key"), 2);

		CHECK(map.size() == 1);
		CHECK(map.find(jni::string::new_string_utf("key"))->second == 1);
	}
}

TEST_CASE("local_frame", "[ref]")
{
	SECTION("pop")
	{
		jni::local_frame frame(4);
		CHECK(frame);

		for (int i = 0; i < 100; ++i)
			jni::string::new_string_utf("in frame").release(); // freed by frame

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
		CHECK(std::string(jni::ref<jni::string>(result)) == "result");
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
}

TEST_CASE("native thread is attached automatically", "[thread]")
{
	std::string result;
	bool app_class_found = false;
	bool attached = false;

	std::thread([&]
	{
		jni::ref<jni::string> s = std::string("from thread");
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
		java_thread = java_lang_thread::call_static_method<"currentThread", java_lang_thread()>();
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

		java_thread = java_lang_thread::call_static_method<"currentThread", java_lang_thread()>();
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
