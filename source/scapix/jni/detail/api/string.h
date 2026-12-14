/*
	scapix/jni/detail/api/string.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_DETAIL_API_STRING_H
#define SCAPIX_JNI_DETAIL_API_STRING_H

#include <scapix/jni/env.h>

namespace scapix::jni::detail::api {

template <typename Char, bool Critical>
struct string_chars;

template <>
struct string_chars<jchar, false>
{
	static const jchar* get(jstring str, jboolean* is_copy) noexcept { return env()->GetStringChars(str, is_copy); }
	static void release(jstring str, const jchar* chars) noexcept { env()->ReleaseStringChars(str, chars); }
};

template <>
struct string_chars<jchar, true>
{
	static const jchar* get(jstring str, jboolean* is_copy) noexcept { return env()->GetStringCritical(str, is_copy); }
	static void release(jstring str, const jchar* chars) noexcept { env()->ReleaseStringCritical(str, chars); }
};

template <>
struct string_chars<char, false>
{
	static const char* get(jstring str, jboolean* is_copy) noexcept { return env()->GetStringUTFChars(str, is_copy); }
	static void release(jstring str, const char* chars) noexcept { env()->ReleaseStringUTFChars(str, chars); }
};

} // namespace scapix::jni::detail::api

#endif // SCAPIX_JNI_DETAIL_API_STRING_H
