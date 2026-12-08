/*
	scapix/jni/cpp_object.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_CPP_OBJECT_H
#define SCAPIX_JNI_CPP_OBJECT_H

#include <cassert>
#include <memory>
#include <tuple>
#include <utility>
#include <concepts>
#include <scapix/core/fixed_string.h>
#include <scapix/jni/object.h>
#include <scapix/jni/object_traits.h>
#include <scapix/jni/convert.h>
#include <scapix/jni/fwd/native_method.h>

namespace scapix::jni {

// Java object (com.scapix.CppObject) holding C++ object (peer), derived from cpp_object_peer<T>.

class cpp_object;

template <fixed_string ClassName, typename T>
class cpp_object_of;

// cpp_object_peer_base holds ref<cpp_object> before cpp_object is complete.

template<>
struct object_traits<cpp_object>
{
	static constexpr fixed_string class_name = "com/scapix/CppObject";
	using base_classes = std::tuple<object<>>;
};

class cpp_object_peer_base
{
protected:

	cpp_object_peer_base() = default;
	cpp_object_peer_base(const cpp_object_peer_base&) {}
	cpp_object_peer_base(cpp_object_peer_base&&) = default;
	cpp_object_peer_base& operator =(const cpp_object_peer_base&) { return *this; }
	cpp_object_peer_base& operator =(cpp_object_peer_base&&) = default;

private:

	template <fixed_string, typename>
	friend class cpp_object_of;

	template <typename Jni, typename Cpp>
	friend struct jni::convert;

	friend class cpp_object;

	// Called only through cpp_object_peer_base, never through derived T: members of T with the same names do not hide them.

	void attach(ref<cpp_object> obj, std::shared_ptr<cpp_object_peer_base> shared_this);

	// to do: with indirect inheritance support,
	// wrappers should depend on actual object type.

	template <fixed_string ClassName, typename T>
	local_ref<cpp_object_of<ClassName, T>> java_object(std::shared_ptr<T> shared_this)
	{
		local_ref<cpp_object_of<ClassName, T>> local(static_pointer_cast<cpp_object_of<ClassName, T>>(wrapper));

		if (!local)
		{
			local = new_object<cpp_object_of<ClassName, T>>();
			attach(local, std::move(shared_this));
		}

		return local;
	}

	// Last Java object attached: cleared when it is garbage collected, maybe before its cleanup
	// (C++ object returned to Java again gets a new Java object).

	weak_ref<cpp_object> wrapper;

};

class cpp_object : public object<"com/scapix/CppObject">
{
	// com.scapix.CppObject: static void release(long ptr)
	// Called on cleanup thread (see Cleanup.java).
	// Releases only the reference owned by the Java object: never touches C++ object, which can already have another Java object.

	static void release(ref<jni::class_>, jlong ptr)
	{
		delete reinterpret_cast<std::shared_ptr<cpp_object_peer_base>*>(ptr);
	}

public:

	using native_methods = jni::native_methods
	<
		class_name,
		native_method("release", release)
	>;

	// Reference to C++ object owned by this Java object (Java field "ptr").

	const std::shared_ptr<cpp_object_peer_base>& shared_peer() const
	{
		auto p = reinterpret_cast<const std::shared_ptr<cpp_object_peer_base>*>(get_field<"ptr", jlong>());
		assert(p);
		return *p;
	}

	cpp_object_peer_base* peer() const
	{
		auto p = reinterpret_cast<const std::shared_ptr<cpp_object_peer_base>*>(get_field<"ptr", jlong>());
		return p ? p->get() : nullptr;
	}

};

// Java object is attached (CppObject.attach()) before it is remembered:
// if attaching fails, Java object without C++ object is never returned to Java.

inline void cpp_object_peer_base::attach(ref<cpp_object> obj, std::shared_ptr<cpp_object_peer_base> shared_this)
{
	auto p = std::make_unique<std::shared_ptr<cpp_object_peer_base>>(std::move(shared_this));
	obj->call_method<"attach", void(jlong)>(reinterpret_cast<jlong>(p.get()));
	p.release();

	wrapper = std::move(obj);
}

// Java class ClassName (derived from com.scapix.CppObject) with C++ peer T.

template <fixed_string ClassName, typename T>
class cpp_object_of : public object<ClassName, cpp_object>
{
	using base = object<ClassName, cpp_object>;

public:

	// Wrapper of existing C++ object (attached by caller): no Java constructor is called,
	// so wrapper classes must not have field initializers.

	static local_ref<cpp_object_of> new_object()
	{
		return jni::alloc_object<cpp_object_of>();
	}

	// Native method called by Java constructor: creates C++ peer T(args...) of thiz.
	// No 'universal reference' arguments, as types are explicitly specified, not deduced.

	template <typename ...Args>
	static void init(ref<cpp_object_of> thiz, Args... args)
	{
		std::shared_ptr<cpp_object_peer_base> obj = std::make_shared<T>(std::forward<Args>(args)...);
		cpp_object_peer_base* ptr = obj.get();
		ptr->attach(std::move(thiz), std::move(obj));
	}

	T* peer() const { return static_cast<T*>(base::peer()); }

};

// to do: inheritance should be private

template <typename>
class cpp_object_peer : public cpp_object_peer_base
{
protected:

	cpp_object_peer() = default;
	cpp_object_peer(const cpp_object_peer&) = default;
	cpp_object_peer(cpp_object_peer&&) = default;
	cpp_object_peer& operator =(const cpp_object_peer&) = default;
	cpp_object_peer& operator =(cpp_object_peer&&) = default;

};

template <std::derived_from<cpp_object_peer_base> T, fixed_string ClassName>
T& convert_this(ref<object<ClassName>> x)
{
	return *ref<cpp_object_of<ClassName, T>>(x)->peer();
}

template <fixed_string ClassName, std::derived_from<cpp_object_peer_base> T>
struct convert<ref<object<ClassName>>, std::shared_ptr<T>>
{
	static std::shared_ptr<T> cpp(ref<cpp_object_of<ClassName, T>> v)
	{
		if (!v)
			return nullptr;

		return std::static_pointer_cast<T>(v->shared_peer());
	}

	static ref<cpp_object_of<ClassName, T>> jni(std::shared_ptr<T> v)
	{
		if (!v)
			return nullptr;

		cpp_object_peer_base& base = *v;
		return base.java_object<ClassName>(std::move(v));
	}
};

} // namespace scapix::jni

#endif // SCAPIX_JNI_CPP_OBJECT_H
