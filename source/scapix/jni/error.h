/*
	scapix/jni/error.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_ERROR_H
#define SCAPIX_JNI_ERROR_H

#include <stdexcept>

namespace scapix::jni {

// Thrown by scapix::jni on failure: jni::error if JNI function failed without Java exception,
// jni::java_exception (derived from jni::error) if Java exception was thrown.

class error : public std::runtime_error
{
public:

	using std::runtime_error::runtime_error;

};

} // namespace scapix::jni

#endif // SCAPIX_JNI_ERROR_H
