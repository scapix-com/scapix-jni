/*
	scapix/jni/env.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_ENV_H
#define SCAPIX_JNI_ENV_H

#include <jni.h>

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

env_ptr is trivially destructible, so reading it is a plain TLS load.

thread_env detaches the thread on exit. Being a thread_local with a destructor,
every access to it goes through a TLS init guard, so it is only touched (via addr())
where JNIEnv is obtained from the JVM: get_env(), attach_current_thread*(), create_vm().

*/

inline constinit thread_local JNIEnv* env_ptr = nullptr;

struct thread_env
{
	~thread_env()
	{
		if (env_ptr && jvm())
			jvm()->DetachCurrentThread();
	}

	env_addr addr() noexcept { return { &env_ptr }; }
};

inline thread_local thread_env env_;

} // namespace detail

inline jint get_env(jint version = JNI_VERSION_1_6) noexcept
{
	return detail::jvm()->GetEnv(detail::env_.addr(), version);
}

inline jint attach_current_thread(JavaVMAttachArgs* args = nullptr) noexcept
{
	return detail::jvm()->AttachCurrentThread(detail::env_.addr(), args);
}

inline jint attach_current_thread_as_daemon(JavaVMAttachArgs* args = nullptr) noexcept
{
	return detail::jvm()->AttachCurrentThreadAsDaemon(detail::env_.addr(), args);
}

inline jint detach_current_thread() noexcept
{
	detail::env_ptr = nullptr;
	return detail::jvm()->DetachCurrentThread();
}

namespace detail {

inline JNIEnv* env() noexcept
{
#ifdef SCAPIX_JNI_AUTO_ATTACH_THREAD

	if (!env_ptr) [[unlikely]]
		attach_current_thread();

#endif

	return env_ptr;
}

} // namespace detail
} // namespace scapix::jni

#endif // SCAPIX_JNI_ENV_H
