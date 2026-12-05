/*
	scapix/jni/exception.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_EXCEPTION_H
#define SCAPIX_JNI_EXCEPTION_H

#include <memory>
#include <stdexcept>
#include <scapix/jni/ref.h>
#include <scapix/jni/throwable.h>
#include <scapix/jni/detail/exception.h>

namespace scapix::jni {

/*

Exception thrown by scapix::jni: Java exception, or JNI function reported an error without Java exception.

what(): Java exception: Throwable.toString(), like "java.lang.IllegalStateException: message".

Holds global reference to Java exception: usable after the JNI frame it was thrown in returns, and on other threads.
Thrown from native method: its Java exception is thrown to Java caller.

*/

class exception : public std::runtime_error
{
public:

	// JNI error without Java exception.

	using std::runtime_error::runtime_error;

	// Java exception (must not be null).

	explicit exception(ref<jni::throwable> e) : runtime_error(detail::describe(e)), throwable_(std::make_shared<global_ref<jni::throwable>>(e)) {}

	ref<jni::throwable> throwable() const noexcept
	{
		if (throwable_)
			return *throwable_;

		return nullptr;
	}

	// Java exception as T, or null if it is not T or there is no Java exception.

	template <object_convertible_to<jni::throwable> T>
	ref<T> instance_of() const
	{
		if (throwable_)
			return (*throwable_)->instance_of<T>();

		return nullptr;
	}

private:

	// Shared, not copied: copy does not throw or call JNI (exception objects may be copied, e.g. by std::current_exception).

	std::shared_ptr<const global_ref<jni::throwable>> throwable_;

};

} // namespace scapix::jni

#endif // SCAPIX_JNI_EXCEPTION_H
