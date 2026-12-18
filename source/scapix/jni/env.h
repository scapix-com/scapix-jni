/*
	scapix/jni/env.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_ENV_H
#define SCAPIX_JNI_ENV_H

#include <jni.h>
#include <scapix/jni/config.h>

namespace scapix::jni {
namespace detail {

/*

jni.h (JDK) uses void** type:

	jint JNI_CreateJavaVM(JavaVM**, void**, void*);
	jint AttachCurrentThread(JavaVM*, void**, void*);
	jint AttachCurrentThreadAsDaemon(JavaVM*, void**, void*);

jni.h (Android NDK) uses JNIEnv** type:

	jint JNI_CreateJavaVM(JavaVM**, JNIEnv**, void*);
	jint AttachCurrentThread(JavaVM*, JNIEnv**, void*);
	jint AttachCurrentThreadAsDaemon(JavaVM*, JNIEnv**, void*);

*/

struct env_addr
{
	operator JNIEnv**() const noexcept { return ptr; }
	operator void**() const noexcept { return reinterpret_cast<void**>(ptr); }

	JNIEnv** ptr;
};

inline JavaVM* jvm_ptr;

inline JavaVM* jvm() noexcept
{
	return jvm_ptr;
}

/*

env_ptr and attached are trivially destructible, so accessing them is a plain TLS access.

A thread attached by us (attach_current_thread*() on a thread that was not attached yet, or create_vm())
is detached on exit. Threads attached by the JVM (Java threads) or by other code are not ours to detach.

thread_detach is a block-scope thread_local, so its destructor is registered on first set_attached()
in each thread, on all platforms. A namespace-scope thread_local with a destructor would need
a TLS init guard on every access, and on Windows would be initialized in every thread.

*/

inline constinit thread_local JNIEnv* env_ptr = nullptr;
inline constinit thread_local bool attached = false;

inline env_addr env_ptr_addr() noexcept
{
	return { &env_ptr };
}

struct thread_detach
{
	~thread_detach()
	{
		if (attached && jvm())
		{
			jvm()->DetachCurrentThread();

			// later thread exit code must not use stale JNIEnv
			env_ptr = nullptr;
			attached = false;
		}
	}
};

inline void set_attached() noexcept
{
	attached = true;
	[[maybe_unused]] static thread_local thread_detach detach;
}

} // namespace detail

inline jint get_env(jint version = JNI_VERSION_1_6) noexcept
{
	return detail::jvm()->GetEnv(detail::env_ptr_addr(), version);
}

// AttachCurrentThread*() on an already attached thread is a no-op: don't take ownership.

inline jint attach_current_thread(JavaVMAttachArgs* args = nullptr) noexcept
{
	if (get_env() == JNI_OK)
		return JNI_OK;

	jint r = detail::jvm()->AttachCurrentThread(detail::env_ptr_addr(), args);

	if (r == JNI_OK)
		detail::set_attached();

	return r;
}

inline jint attach_current_thread_as_daemon(JavaVMAttachArgs* args = nullptr) noexcept
{
	if (get_env() == JNI_OK)
		return JNI_OK;

	jint r = detail::jvm()->AttachCurrentThreadAsDaemon(detail::env_ptr_addr(), args);

	if (r == JNI_OK)
		detail::set_attached();

	return r;
}

// Detaches only a thread attached by us, so attach_current_thread*() and detach_current_thread()
// can be safely paired on a thread attached by the JVM (Java thread) or by other code.

inline jint detach_current_thread() noexcept
{
	if (!detail::attached)
		return JNI_OK;

	jint r = detail::jvm()->DetachCurrentThread();

	// After DetachCurrentThread(): it may run Java code (uncaught exception handler), and native methods called by it set env_ptr.
	// If it fails (HotSpot: Java frames on the stack), thread is still attached and still ours: detached on exit.

	if (r == JNI_OK)
	{
		detail::env_ptr = nullptr;
		detail::attached = false;
	}

	return r;
}

namespace detail {

// Out of line, so env() is small enough to be inlined everywhere (MSVC doesn't inline it otherwise):
// TLS load and test, with attach as a tail call.

SCAPIX_JNI_NOINLINE inline JNIEnv* attach_slow() noexcept
{
	attach_current_thread();
	return env_ptr;
}

inline JNIEnv* env() noexcept
{
#ifdef SCAPIX_JNI_AUTO_ATTACH_THREAD

	if (!env_ptr) [[unlikely]]
		return attach_slow();

#endif

	return env_ptr;
}

} // namespace detail
} // namespace scapix::jni

#endif // SCAPIX_JNI_ENV_H
