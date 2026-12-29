/*
	scapix/jni/java_exception.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_JAVA_EXCEPTION_H
#define SCAPIX_JNI_JAVA_EXCEPTION_H

#include <memory>
#include <scapix/jni/error.h>
#include <scapix/jni/ref.h>
#include <scapix/jni/throwable.h>
#include <scapix/jni/detail/exception.h>

namespace scapix::jni {

// Java exception thrown in C++.

class java_exception : public error
{
public:

	// e must not be null.

	explicit java_exception(ref<jni::throwable> e) : error(detail::describe(e)), throwable_(std::make_shared<const global_ref<jni::throwable>>(e.new_global())) {}

	// No move: moved-from throwable_ would be null.

	java_exception(const java_exception&) = default;
	java_exception& operator =(const java_exception&) = default;

	// Borrowed from this exception (shared by its copies).

	ref<jni::throwable> throwable() const noexcept
	{
		return *throwable_;
	}

	// Java exception as T, or null if it is not T. Borrowed, like throwable().

	template <object_convertible_to<jni::throwable> T>
	ref<T> instance_of() const
	{
		return (*throwable_)->instance_of<T>();
	}

private:

	// Shared, not copied: copy does not throw or call JNI (exception objects may be copied, e.g. by std::current_exception).

	std::shared_ptr<const global_ref<jni::throwable>> throwable_;

};

} // namespace scapix::jni

#endif // SCAPIX_JNI_JAVA_EXCEPTION_H
