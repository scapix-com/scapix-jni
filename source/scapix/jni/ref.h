/*
	scapix/jni/ref.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_REF_H
#define SCAPIX_JNI_REF_H

#include <cstddef>
#include <concepts>
#include <type_traits>
#include <utility>
#include <scapix/jni/type_traits.h>
#include <scapix/jni/env.h>
#include <scapix/jni/generics.h>
#include <scapix/jni/signature.h>
#include <scapix/jni/detail/api/ref.h>
#include <scapix/jni/fwd/object.h>
#include <scapix/jni/fwd/array.h>
#include <scapix/jni/fwd/ref.h>
#include <scapix/jni/fwd/convert.h>
#include <scapix/jni/config.h>

/*

Ownership is a part of the static type:

ref<T>            borrowed: trivially copyable, does not keep the reference alive (like std::string_view)
local_ref<T>      owns local reference, move-only
global_ref<T>     owns global reference, move-only
weak_ref<T>       owns weak global reference, move-only, lock() to use it

Parameters are ref<T> (passed by value), results are local_ref<T>:

	local_ref<string> name(ref<> obj) { return obj->call_method<"toString", string()>(); }

New references are explicit: new_local(), new_global(), new_weak().

C++ value converts to ref<T> (only as function argument), and to local_ref<T> and global_ref<T>, which own the new Java object:

	local_ref<string> name() { return "text"; }

ref<T> made from a temporary owner dangles, unless it is a function argument:

	auto s = name(obj);        // local_ref<string>
	ref<string> s = name(obj); // dangles, see SCAPIX_JNI_LIFETIMEBOUND

ref<T> converts to ref<B>, for each base class B of T. All conversions are equal for overload resolution: unlike Java,
it does not prefer the most specific class. If a call is ambiguous, specify the class:

	void append(ref<Object>); void append(ref<CharSequence>);

	append(char_sequence);                     // exactly the same class: calls the second one
	append(string_builder);                    // error: ambiguous
	append(ref<CharSequence>(string_builder)); // calls the second one

*/

namespace scapix::jni {

namespace detail {

// Defined in detail/exception.cpp, see detail/exception.h (which includes this header).

[[noreturn]] void throw_failure();

// null h: null result. Otherwise result is never null.

// Api: api::ref<Scope>, api::weak_ref

template <typename Api>
jobject new_ref(jobject h)
{
	if (!h) [[unlikely]]
		return nullptr;

	jobject r = Api::new_ref(h);

	if (!r) [[unlikely]]
		throw_failure();

	return r;
}

// Null result: h is null, or its object is garbage collected.
// NewLocalRef() and NewGlobalRef() also return null when they fail: object is then still alive.

template <scope Scope>
jobject lock_ref(jweak h)
{
	if (!h) [[unlikely]]
		return nullptr;

	jobject r = api::ref<Scope>::new_ref(h);

	if (!r && !env()->IsSameObject(h, nullptr)) [[unlikely]]
		throw_failure();

	return r;
}

} // namespace detail

// arrow_proxy

template <typename T>
struct arrow_proxy
{
	T* operator -> () && noexcept { return &value; }

	T value;
};

// Cpp is not something other ref constructors accept (ref, jobject, nullptr_t, etc.): avoids recursive constraint satisfaction.

template <typename Cpp>
concept cpp_value = !ref_type<std::remove_cvref_t<Cpp>> && !std::is_convertible_v<std::remove_cvref_t<Cpp>, jobject>;

template <typename J, typename Cpp>
concept has_convert_jni = cpp_value<Cpp> && requires (Cpp&& cpp)
{
	{ convert_t<J, Cpp>::jni(std::forward<Cpp>(cpp)) } -> std::convertible_to<local_ref<J>>;
};

template <typename J, typename Cpp>
concept has_convert_cpp = cpp_value<Cpp> && requires (const ref<J>& jni)
{
	{ convert_t<J, Cpp>::cpp(jni) } -> std::convertible_to<std::remove_cvref_t<Cpp>>;
};

/*

ref

Borrowed reference: one pointer, trivially copyable and destructible.

*/

template <typename T>
class SCAPIX_JNI_GSL_POINTER(T) ref
{
public:

	static_assert(!std::is_const_v<T>, "ref<const T>: Java objects have no const, use ref<T> (for read-only array elements, use elements())");
	static_assert(std::is_same_v<T, remove_erased_t<T>>, "ref<erased<T>>: erased is used only in signatures, use ref<T>");
	static_assert(detail::check_bounds<T>());

	using element_type = element_type_t<T>;
	using handle_type = handle_type_t<element_type>;

	ref(std::nullptr_t = nullptr) noexcept : handle_(nullptr) {}

	explicit(!std::is_same_v<ref, ref<>>) ref(jobject h) noexcept : handle_(h) {}

	template <object_convertible_to<T> Y>
	ref(ref<Y> r) noexcept : handle_(r.handle()) {}

	template <object_convertible_to<T> Y, scope S>
	ref(const owned_ref<Y, S>& r SCAPIX_JNI_LIFETIMEBOUND) noexcept : handle_(r.handle()) {}

	// C++ value: new Java object is owned by storage, which lives until the end of the caller's full-expression.
	// Always use the default argument.

	template <typename X>
		requires has_convert_jni<T, X>
	ref(X&& x, local_ref<T>&& storage SCAPIX_JNI_LIFETIMEBOUND = local_ref<T>())
		: handle_((storage = convert_jni<T>(std::forward<X>(x))).handle())
	{
	}

	template <object_convertible_to<T> Y, scope S>
	ref& operator = (const owned_ref<Y, S>& r) noexcept
	{
		return *this = ref(r);
	}

	// Would always dangle: temporary is destroyed at the end of the full-expression.

	template <typename X>
		requires owned_ref_type<X> || has_convert_jni<T, X>
	ref& operator = (X&&) = delete;

	template <typename X>
		requires has_convert_cpp<T, X>
	operator X() const
	{
		return convert_cpp<X>(*this);
	}

	arrow_proxy<element_type> operator -> () const noexcept { return arrow_proxy<element_type>(get()); }
	element_type operator * () const noexcept { return get(); }

	auto operator [] (jsize i) const requires object_array<T> { return get()[i]; }

	explicit operator bool() const noexcept { return handle_ != nullptr; }
	element_type get() const noexcept { return element_type{ handle() }; }
	handle_type handle() const noexcept { return static_cast<handle_type>(handle_); }

	// New reference to the same object. Null if this is null, otherwise never null: jni::error is thrown if JNI fails.

	[[nodiscard]] local_ref<T> new_local() const { return local_ref<T>(detail::new_ref<detail::api::ref<scope::local>>(handle())); }
	[[nodiscard]] global_ref<T> new_global() const { return global_ref<T>(detail::new_ref<detail::api::ref<scope::global>>(handle())); }
	[[nodiscard]] weak_ref<T> new_weak() const { return weak_ref<T>(detail::new_ref<detail::api::weak_ref>(handle())); }

private:

	jobject handle_;

};

// ref(owner): ref<T>, for example to borrow from a named owner in conditional operator.

template <typename T, scope Scope>
ref(const owned_ref<T, Scope>&) -> ref<T>;

/*

owned_ref: local_ref, global_ref

Owner: move-only, one pointer.

Derived from ref<T>, so overload resolution and template argument deduction prefer exactly the same T:

	void f(ref<string>); void f(ref<>);       // f(local_ref<string>) calls the first one
	template <typename T> void g(ref<array<T>>); // g(local_ref<array<jint>>) deduces T

Privately, so owner can't be bound to ref<T>& and reseated (leaking its reference, and deleting one it does not own).
Overload resolution and deduction ignore access. ref<T> parameter is then initialized by ref constructor from owned_ref,
which does not need access to the base class. const ref<T>& parameter does not accept owners: pass ref<T> by value.

*/

template <typename T, scope Scope>
class SCAPIX_JNI_TRIVIAL_ABI SCAPIX_JNI_GSL_OWNER(T) owned_ref : private ref<T>
{
	using base = ref<T>;

public:

	using element_type = typename base::element_type;
	using handle_type = typename base::handle_type;

	owned_ref(std::nullptr_t = nullptr) noexcept {}

	// Takes ownership of h.

	explicit owned_ref(jobject h) noexcept : base(h) {}

	owned_ref(owned_ref&& r) noexcept : base(r.release()) {}

	template <object_convertible_to<T> Y>
	owned_ref(owned_ref<Y, Scope>&& r) noexcept : base(r.release()) {}

	// C++ value: owns reference to a new Java object.

	template <typename X>
		requires has_convert_jni<T, X>
	owned_ref(X&& x)
	{
		local_ref<T> r = convert_jni<T>(std::forward<X>(x));

		if constexpr (Scope == scope::local)
			*this = std::move(r);
		else
			*this = r.new_global();
	}

	// New reference is explicit: use r.new_local() or r.new_global().

	template <typename Y>
	owned_ref(ref<Y>) = delete;

	~owned_ref()
	{
		if (base::handle())
			detail::api::ref<Scope>::delete_ref(base::handle());
	}

	owned_ref& operator = (owned_ref&& r) noexcept
	{
		reset(r.release().handle());
		return *this;
	}

	template <typename X>
		requires has_convert_cpp<T, X>
	operator X() const
	{
		return convert_cpp<X>(static_cast<const base&>(*this));
	}

	using base::operator ->;
	using base::operator [];
	using base::operator bool;
	using base::new_local;
	using base::new_global;
	using base::new_weak;

	// Not using-declarations: result borrows from this owner.

	element_type operator * () const noexcept SCAPIX_JNI_LIFETIMEBOUND { return base::get(); }
	element_type get() const noexcept SCAPIX_JNI_LIFETIMEBOUND { return base::get(); }
	handle_type handle() const noexcept SCAPIX_JNI_LIFETIMEBOUND { return base::handle(); }

	// Delete owned reference, and take ownership of h.

	void reset(jobject h = nullptr) noexcept
	{
		owned_ref old(release().handle());
		static_cast<base&>(*this) = base(h);
	}

	// Give up ownership. Local reference is then owned by JNI local frame, which frees it
	// when the native method returns (or local_frame is popped): result is valid until then.

	[[nodiscard]] ref<T> release() noexcept
	{
		return std::exchange(static_cast<base&>(*this), nullptr);
	}

};

// weak_ref
//
// Weak global reference: move-only, one pointer.
// Object can be garbage collected at any time, so it is not a ref (and has no operator bool): use lock() to access the object.
// Not a key for containers: use weak_map (see weak_map.h).

template <typename T>
class SCAPIX_JNI_TRIVIAL_ABI weak_ref
{
public:

	using element_type = typename ref<T>::element_type; // T is checked by ref<T>

	weak_ref(std::nullptr_t = nullptr) noexcept {}

	// Takes ownership of h, which must be a weak global reference (jweak is the same type as jobject).

	explicit weak_ref(jweak h) noexcept : handle_(h) {}

	weak_ref(weak_ref&& r) noexcept : handle_(std::exchange(r.handle_, nullptr)) {}

	template <object_convertible_to<T> Y>
	weak_ref(weak_ref<Y>&& r) noexcept : handle_(std::exchange(r.handle_, nullptr)) {}

	~weak_ref()
	{
		if (handle_)
			detail::api::weak_ref::delete_ref(handle_);
	}

	weak_ref& operator = (weak_ref&& r) noexcept
	{
		weak_ref old(std::move(r));
		std::swap(handle_, old.handle_);
		return *this;
	}

	// Null if weak_ref is null, or the object is garbage collected: result must be checked.
	// Throws jni::error if JNI fails.

	[[nodiscard]] local_ref<T> lock() const { return local_ref<T>(detail::lock_ref<scope::local>(handle_)); }
	[[nodiscard]] global_ref<T> lock_global() const { return global_ref<T>(detail::lock_ref<scope::global>(handle_)); }

	// Without creating a reference to the object, or keeping it alive.
	// expired(): once true, stays true. False can be outdated already: use lock() to access the object.

	[[nodiscard]] bool expired() const noexcept { return refers_to(nullptr); }
	[[nodiscard]] bool refers_to(ref<> obj) const noexcept { return detail::env()->IsSameObject(handle_, obj.handle()); }

private:

	template <typename>
	friend class weak_ref;

	jobject handle_ = nullptr;

};

// Identity: same Java object. Also compares owners.

template <typename T1, typename T2>
inline bool operator == (ref<T1> a, ref<T2> b)
{
	return detail::env()->IsSameObject(a.handle(), b.handle());
}

} // namespace scapix::jni

#endif // SCAPIX_JNI_REF_H
