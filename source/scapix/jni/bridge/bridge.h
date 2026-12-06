/*
	scapix/jni/bridge/bridge.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_BRIDGE_BRIDGE_H
#define SCAPIX_JNI_BRIDGE_BRIDGE_H

#include <cassert>
#include <memory>
#include <utility>
#include <concepts>
#include <scapix/jni/object.h>
#include <scapix/jni/convert.h>
#include <scapix/jni/fwd/native_method.h>

namespace scapix::jni {
namespace bridge {

class bridge_peer_base;

class bridge_;

class bridge : public object<"com/scapix/Bridge">
{
public:

	using nop = object<"com/scapix/Bridge$Nop">;

	void set_peer(bridge_peer_base* p) { set_field<"ptr", jlong>(reinterpret_cast<jlong>(p)); }
	bridge_peer_base* peer() const { return reinterpret_cast<bridge_peer_base*>(get_field<"ptr", jlong>()); }

};

template <fixed_string ClassName, typename T>
class bridge_object : public object<ClassName, bridge>
{
	using base = object<ClassName, bridge>;

public:

	static local_ref<bridge_object> new_object()
	{
		return jni::new_object<bridge_object, void(ref<typename base::nop>)>(nullptr);
	}

	T* peer() const { return static_cast<T*>(base::peer()); }

};

template <fixed_string ClassName, typename T, typename ...Args>
void init(ref<bridge_object<ClassName, T>> thiz, Args... args);

class bridge_peer_base
{
protected:

	bridge_peer_base() = default;
	bridge_peer_base(const bridge_peer_base&) {}
	bridge_peer_base(bridge_peer_base&&) = default;
	bridge_peer_base& operator =(const bridge_peer_base&) { return *this; }
	bridge_peer_base& operator =(bridge_peer_base&&) = default;

private:

	template <fixed_string ClassName, typename T, typename ...Args>
	friend void jni::bridge::init(ref<bridge_object<ClassName, T>> thiz, Args... args);

	template <typename Jni, typename Cpp>
	friend struct jni::convert;

	friend class jni::bridge::bridge_;

	// Called only through bridge_peer_base, never through derived T: members of T with the same names do not hide them.

	void attach(ref<bridge> obj, std::shared_ptr<bridge_peer_base> shared_this)
	{
		assert(!wrapper);
		assert(!self);

		wrapper = std::move(obj);
		self = std::move(shared_this);

		wrapper->set_peer(this);
	}

	// to do: with indirect inheritance support,
	// wrappers should depend on actual object type.

	template <fixed_string ClassName, typename T>
	local_ref<bridge_object<ClassName, T>> java_object(std::shared_ptr<T> shared_this)
	{
		local_ref<bridge_object<ClassName, T>> local(static_pointer_cast<bridge_object<ClassName, T>>(wrapper));

		if (!local)
		{
			local = new_object<bridge_object<ClassName, T>>();
			attach(local, std::move(shared_this));
		}

		return local;
	}

	const std::shared_ptr<bridge_peer_base>& shared()
	{
		assert(self);
		return self;
	}

	void finalize()
	{
		wrapper.reset();
		self.reset(); // might destroy this object
	}

	weak_ref<bridge> wrapper;
	std::shared_ptr<bridge_peer_base> self;

};

// to do: inheritance should be private

template <typename>
class bridge_peer : public bridge_peer_base
{
protected:

	bridge_peer() = default;
	bridge_peer(const bridge_peer&) = default;
	bridge_peer(bridge_peer&&) = default;
	bridge_peer& operator =(const bridge_peer&) = default;
	bridge_peer& operator =(bridge_peer&&) = default;

};

// No 'universal reference' arguments, as types are explicitly specified, not deduced.

template <fixed_string ClassName, typename T, typename ...Args>
void init(ref<bridge_object<ClassName, T>> thiz, Args... args)
{
	std::shared_ptr<bridge_peer_base> obj = std::make_shared<T>(std::forward<Args>(args)...);
	bridge_peer_base* ptr = obj.get();
	ptr->attach(std::move(thiz), std::move(obj));
}

class bridge_
{
public:

	using native_methods = jni::native_methods
	<
		bridge::class_name,
		native_method("finalize", &bridge_peer_base::finalize)
	>;

};

} // namespace bridge

template <std::derived_from<bridge::bridge_peer_base> T, fixed_string ClassName>
T& convert_this(ref<object<ClassName>> x)
{
	return *ref<bridge::bridge_object<ClassName, T>>(x)->peer();
}

template <fixed_string ClassName, std::derived_from<bridge::bridge_peer_base> T>
struct convert<ref<object<ClassName>>, std::shared_ptr<T>>
{
	static std::shared_ptr<T> cpp(ref<bridge::bridge_object<ClassName, T>> v)
	{
		if (!v)
			return nullptr;

		bridge::bridge_peer_base& base = *v->peer();
		return std::static_pointer_cast<T>(base.shared());
	}

	static ref<bridge::bridge_object<ClassName, T>> jni(std::shared_ptr<T> v)
	{
		if (!v)
			return nullptr;

		bridge::bridge_peer_base& base = *v;
		return base.java_object<ClassName>(std::move(v));
	}
};

} // namespace scapix::jni

#endif // SCAPIX_JNI_BRIDGE_BRIDGE_H
