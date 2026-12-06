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

	const std::shared_ptr<cpp_object_peer_base>& shared()
	{
		assert(self);
		return self;
	}

	void finalize()
	{
		wrapper.reset();
		self.reset(); // might destroy this object
	}

	weak_ref<cpp_object> wrapper;
	std::shared_ptr<cpp_object_peer_base> self;

};

class cpp_object : public object<"com/scapix/CppObject">
{
public:

	using nop = object<"com/scapix/CppObject$Nop">;

	using native_methods = jni::native_methods
	<
		class_name,
		native_method("finalize", &cpp_object_peer_base::finalize)
	>;

	void set_peer(cpp_object_peer_base* p) { set_field<"ptr", jlong>(reinterpret_cast<jlong>(p)); }
	cpp_object_peer_base* peer() const { return reinterpret_cast<cpp_object_peer_base*>(get_field<"ptr", jlong>()); }

};

inline void cpp_object_peer_base::attach(ref<cpp_object> obj, std::shared_ptr<cpp_object_peer_base> shared_this)
{
	assert(!wrapper);
	assert(!self);

	wrapper = std::move(obj);
	self = std::move(shared_this);

	wrapper->set_peer(this);
}

// Java class ClassName (derived from com.scapix.CppObject) with C++ peer T.

template <fixed_string ClassName, typename T>
class cpp_object_of : public object<ClassName, cpp_object>
{
	using base = object<ClassName, cpp_object>;

public:

	static local_ref<cpp_object_of> new_object()
	{
		return jni::new_object<cpp_object_of, void(ref<typename base::nop>)>(nullptr);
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

		cpp_object_peer_base& base = *v->peer();
		return std::static_pointer_cast<T>(base.shared());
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
