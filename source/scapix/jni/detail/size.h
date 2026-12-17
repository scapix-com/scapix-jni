/*
	scapix/jni/detail/size.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_DETAIL_SIZE_H
#define SCAPIX_JNI_DETAIL_SIZE_H

#include <cstddef>
#include <limits>
#include <stdexcept>
#include <jni.h>

namespace scapix::jni::detail {

// C++ size -> Java size: throws std::length_error instead of truncating.
// (max)(): not expanded as Windows max() macro.

constexpr jsize to_jsize(std::size_t size)
{
	if (size > static_cast<std::size_t>((std::numeric_limits<jsize>::max)()))
		throw std::length_error("scapix::jni: size exceeds maximum size of Java array or string");

	return static_cast<jsize>(size);
}

} // namespace scapix::jni::detail

#endif // SCAPIX_JNI_DETAIL_SIZE_H
