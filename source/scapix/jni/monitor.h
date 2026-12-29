/*
	scapix/jni/monitor.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_MONITOR_H
#define SCAPIX_JNI_MONITOR_H

#include <type_traits>
#include <utility>
#include <cassert>
#include <scapix/jni/ref.h>
#include <scapix/jni/type_traits.h>
#include <scapix/jni/detail/exception.h>

namespace scapix::jni {

// RAII wrapper for MonitorEnter()/MonitorExit().
//
// Monitor must be exited on the same thread it was entered on.
//
// Ref is deduced:
//
// monitor m(obj);              // ref, or named owner: borrowed, must be alive (not only the object) while monitor is active
// monitor m(std::move(obj));   // moved (or temporary) owner: monitor takes ownership

template <ref_type Ref = ref<>>
class monitor
{
public:

	explicit monitor(std::type_identity_t<Ref> obj) // not deduced here, see deduction guides below
		: object_(std::move(obj))
	{
		assert(object_);
		detail::check_result(detail::env()->MonitorEnter(object_.handle()));
	}

	monitor(const monitor&) = delete;
	monitor& operator = (const monitor&) = delete;

	monitor(monitor&& source) noexcept
		: object_(std::exchange(source.object_, nullptr))
	{
	}

	monitor& operator = (monitor&& source) noexcept
	{
		monitor(std::move(source)).swap(*this);
		return *this;
	}

	~monitor()
	{
		if (object_)
		{
			[[maybe_unused]] auto result = detail::env()->MonitorExit(object_.handle());
			assert(result == 0);
		}
	}

	explicit operator bool() const noexcept { return bool(object_); }
	ref<java_t<Ref>> get() const noexcept { return object_; }

	void reset() noexcept
	{
		monitor().swap(*this);
	}

	void swap(monitor& source) noexcept
	{
		using std::swap;
		swap(object_, source.object_);
	}

private:

	monitor() noexcept = default;

	Ref object_;

};

template <typename T>
monitor(ref<T>) -> monitor<ref<T>>;

template <typename T, scope Scope>
monitor(owned_ref<T, Scope>&&) -> monitor<owned_ref<T, Scope>>;

template <ref_type Ref>
inline void swap(monitor<Ref>& a, monitor<Ref>& b) noexcept
{
	a.swap(b);
}

} // namespace scapix::jni

#endif // SCAPIX_JNI_MONITOR_H
