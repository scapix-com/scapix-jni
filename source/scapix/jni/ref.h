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
#include <scapix/core/type_traits.h>
#include <scapix/jni/type_traits.h>
#include <scapix/jni/env.h>
#include <scapix/jni/signature.h>
#include <scapix/jni/element.h>
#include <scapix/jni/detail/api/ref.h>
#include <scapix/jni/fwd/object.h>
#include <scapix/jni/fwd/array.h>
#include <scapix/jni/fwd/ref.h>
#include <scapix/jni/fwd/convert.h>
#include <scapix/jni/config.h>

namespace scapix::jni {

// arrow_proxy

template <typename T>
struct arrow_proxy
{
	T* operator -> () && noexcept { return &value; }

	T value;
};

// Cpp is not something other ref constructors accept (ref, jobject, nullptr_t, etc.): avoids recursive constraint satisfaction.

template <typename J, typename Cpp>
concept has_convert_jni = !ref_type<std::remove_cvref_t<Cpp>> && !std::is_convertible_v<std::remove_cvref_t<Cpp>, jobject> && requires (Cpp&& cpp)
{
	{ convert_t<J, Cpp>::jni(std::forward<Cpp>(cpp)) };
	requires std::constructible_from<ref<J>, decltype(convert_t<J, Cpp>::jni(std::forward<Cpp>(cpp)))>;
};

template <typename J, typename Cpp>
concept has_convert_cpp = !ref_type<std::remove_cvref_t<Cpp>> && !std::is_convertible_v<std::remove_cvref_t<Cpp>, jobject> && requires (const ref<J>& jni)
{
	{ convert_t<J, Cpp>::cpp(jni) } -> std::convertible_to<std::remove_cvref_t<Cpp>>;
};

/*

Implementation for owning reference types: local_ref, global_ref, weak_ref.

*/

template <typename T, scope Scope>
class SCAPIX_JNI_TRIVIAL_ABI ref
{
public:

	static_assert(!std::is_const_v<T>, "ref<const T>: Java objects have no const, use ref<T> (for read-only array elements, use elements())");
	static_assert(std::is_same_v<T, remove_erased_t<T>>, "ref<erased<T>>: erased is used only in signatures, use ref<T>");

	using element_type = element_type_t<T>;
	using handle_type = handle_type_t<element_type>;

	constexpr scope get_scope() const noexcept { return Scope; }

	ref(std::nullptr_t = nullptr) noexcept : handle_(nullptr) {}
	explicit ref(jobject h) noexcept : handle_(h) {}

	ref(const ref& r) : handle_(new_ref(r)) {}

	template <object_convertible_to<element_type> Y, scope S>
	ref(const ref<Y, S>& r) : handle_(new_ref(r)) {}

	ref(ref&& r) noexcept : handle_(r.release()) {}

	template <object_convertible_to<element_type> Y>
	ref(ref<Y, Scope>&& r) noexcept : handle_(r.release()) {}

	template <object_convertible_to<element_type> Y, scope S>
	ref(ref<Y, S>&& r) : handle_(Scope == r.get_scope() ? r.release() : new_ref(r)) {}

	// Not for weak_ref: object can be garbage collected during conversion.

	template <typename X>
		requires (Scope != scope::weak && has_convert_cpp<T, X>)
	operator X() const
	{
		return convert_cpp<X>(*this);
	}

	~ref()
	{
		if (handle())
			detail::api::ref<Scope>::delete_ref(handle());
	}

	ref& operator = (const ref& r)
	{
		ref(r).swap(*this);
		return *this;
	}

	template <object_convertible_to<element_type> Y, scope S>
	ref& operator = (const ref<Y, S>& r)
	{
		ref(r).swap(*this);
		return *this;
	}

	ref& operator = (ref&& r) noexcept
	{
		ref(std::move(r)).swap(*this);
		return *this;
	}

	template <object_convertible_to<element_type> Y, scope S>
	ref& operator = (ref<Y, S>&& r) noexcept (Scope == S)
	{
		ref(std::move(r)).swap(*this);
		return *this;
	}

	arrow_proxy<element_type> operator -> () const noexcept { return arrow_proxy<element_type>(get()); }
	element_type operator * () const noexcept SCAPIX_JNI_LIFETIMEBOUND { return element_type{ handle() }; } // not get(): MSVC /analyze false positive (C26816)

	auto operator [] (jsize i) const requires object_array<T> { return get()[i]; }

	explicit operator bool() const noexcept { return handle() != nullptr; }
	element_type get() const noexcept SCAPIX_JNI_LIFETIMEBOUND { return element_type{ handle() }; }

	auto handle() const noexcept SCAPIX_JNI_LIFETIMEBOUND
	{
		return static_cast<handle_type>(handle_);
	}

	void reset(jobject h = nullptr) noexcept
	{
		ref(h).swap(*this);
	}

	auto release() noexcept
	{
		auto temp(handle());
		handle_ = nullptr;
		return temp;
	}

	void swap (ref& r) noexcept
	{
		using std::swap;
		swap (handle_, r.handle_);
	}

private:

	template <typename Ref>
	static jobject new_ref(const Ref& r)
	{
		return detail::api::ref<Scope>::new_ref(r.handle());
	}

	jobject handle_;

};

/*

Implementation for (conceptually) non-owning reference type: ref.

In reality takes ownership when moved to, and does not take ownership when copied to.
This allows both zero overhead parameters and safe return of temporaries.

When owning semantics is required, use local_ref, global_ref or weak_ref explicitly.

*/

template <typename T>
class SCAPIX_JNI_TRIVIAL_ABI ref<T, scope::generic>
{
public:

	static_assert(!std::is_const_v<T>, "ref<const T>: Java objects have no const, use ref<T> (for read-only array elements, use elements())");
	static_assert(std::is_same_v<T, remove_erased_t<T>>, "ref<erased<T>>: erased is used only in signatures, use ref<T>");

	using element_type = element_type_t<T>;
	using handle_type = handle_type_t<element_type>;

	scope get_scope() const noexcept { return scope_; }

	ref(std::nullptr_t = nullptr) noexcept : handle_(nullptr), scope_(scope::generic) {}

	explicit(!std::is_same_v<ref, ref<>>) ref(jobject h) noexcept : handle_(h), scope_(scope::generic) {}

	ref(const ref& r SCAPIX_JNI_LIFETIMEBOUND) noexcept : handle_(r.handle()), scope_(scope::generic) {}

	template <object_convertible_to<element_type> Y, scope S>
	ref(const ref<Y, S>& r SCAPIX_JNI_LIFETIMEBOUND) noexcept : handle_(r.handle()), scope_(scope::generic) {}

	ref(ref&& r) noexcept : handle_(r.release()), scope_(r.get_scope()) {}

	template <object_convertible_to<element_type> Y, scope S>
	ref(ref<Y, S>&& r) noexcept : handle_(r.release()), scope_(r.get_scope()) {}

	template <typename X>
		requires has_convert_jni<T, X>
	ref(X&& x)
		: ref(convert_jni<T>(std::forward<X>(x)))
	{
	}

	template <typename X>
		requires has_convert_cpp<T, X>
	operator X() const
	{
		return convert_cpp<X>(*this);
	}

	~ref()
	{
		if (handle() && scope_ != scope::generic)
			detail::api::delete_ref(handle(), scope_);
	}

	ref& operator = (const ref& r) noexcept
	{
		ref(r).swap(*this);
		return *this;
	}

	template <object_convertible_to<element_type> Y, scope S>
	ref& operator = (const ref<Y, S>& r) noexcept
	{
		ref(r).swap(*this);
		return *this;
	}

	ref& operator = (ref&& r) noexcept
	{
		ref(std::move(r)).swap(*this);
		return *this;
	}

	template <object_convertible_to<element_type> Y, scope S>
	ref& operator = (ref<Y, S>&& r) noexcept
	{
		ref(std::move(r)).swap(*this);
		return *this;
	}

	arrow_proxy<element_type> operator -> () const noexcept { return arrow_proxy<element_type>(get()); }
	element_type operator * () const noexcept SCAPIX_JNI_LIFETIMEBOUND { return element_type{ handle() }; } // not get(): MSVC /analyze false positive (C26816)

	auto operator [] (jsize i) const requires object_array<T> { return get()[i]; }

	explicit operator bool() const noexcept { return handle() != nullptr; }
	element_type get() const noexcept SCAPIX_JNI_LIFETIMEBOUND { return element_type{ handle() }; }

	auto handle() const noexcept SCAPIX_JNI_LIFETIMEBOUND
	{
		return static_cast<handle_type>(handle_);
	}

	void reset(jobject h = nullptr) noexcept
	{
		ref(h).swap(*this);
	}

	auto release() noexcept
	{
		auto temp(handle());
		handle_ = nullptr;
		return temp;
	}

	void swap (ref& r) noexcept
	{
		using std::swap;
		swap (handle_, r.handle_);
		swap (scope_, r.scope_);
	}

private:

	template <typename X, typename Y, scope Scope>
	friend ref<X, Scope> static_pointer_cast(ref<Y, Scope>&& r);

	ref(jobject h, scope s) noexcept : handle_(h), scope_(s) {}

private:

	jobject handle_;
	scope scope_;

};

// C++20 Class Template Argument Deduction for Alias Templates
//
// MSVC - VS 2019 16.7
// GCC - 10
// Clang - 19

// This explicit deduction guide allows to write:
//
// ref<Type> r;
// global_ref(r);
//
// instead of:
//
// ref<Type> r;
// global_ref<Type>(r);

#if 0 // __cpp_deduction_guides >= 201907L
template <typename T, scope Scope, scope Scope2 = scope::generic>
ref(ref<T, Scope>) -> ref<T, Scope2>;
#endif

template <typename T = object<>>
using local_ref = ref<T, scope::local>;

template <typename T = object<>>
using global_ref = ref<T, scope::global>;

template <typename T = object<>>
using weak_ref = ref<T, scope::weak>;

template <typename T, scope Scope>
inline void swap(ref<T, Scope>& a, ref<T, Scope>& b) noexcept
{
	a.swap(b);
}

template <typename T1, scope S1, typename T2, scope S2>
inline bool operator == (const ref<T1, S1>& a, const ref<T2, S2>& b)
{
	return detail::env()->IsSameObject(a.handle(), b.handle());
}

} // namespace scapix::jni

#endif // SCAPIX_JNI_REF_H
