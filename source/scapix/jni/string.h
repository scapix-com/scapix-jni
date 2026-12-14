/*
	scapix/jni/string.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

// outside of include guard
#include <scapix/jni/detail/object_impl.h>

#ifndef SCAPIX_JNI_STRING_H
#define SCAPIX_JNI_STRING_H

#include <cassert>
#include <concepts>
#include <cstddef>
#include <span>
#include <stdexcept>
#include <scapix/jni/object.h>
#include <scapix/jni/detail/api/string.h>
#include <scapix/jni/config.h>

namespace scapix::jni {

// View of string characters: std::span, released on destruction.
// Does not keep the string alive.
// Char is jchar (UTF-16) or char (JNI modified UTF-8).

template <typename Char, bool Critical = false>
class SCAPIX_JNI_GSL_OWNER(Char) string_chars : public std::span<const Char>
{
	static_assert(!std::same_as<Char, char> || !Critical, "Unsupported parameter combination: <char, critical>");

	using span = std::span<const Char>;
	using api = detail::api::string<Char, Critical>;

public:

	string_chars(const string_chars&) = delete;
	string_chars& operator=(const string_chars&) = delete;

	~string_chars() { release(); }

	const Char& at(std::size_t pos) const
	{
		if (pos >= this->size())
			throw std::out_of_range("scapix::jni::string_chars::at");

		return (*this)[pos];
	}

	jboolean is_copy() const { return is_copy_; }

	// After a call to release() this is an empty span.

	void release()
	{
		if (this->data())
		{
			api::release_chars(string_, this->data());
			span::operator=(span());
		}
	}

private:

	friend class string;

	string_chars(jstring string, jsize size) :
		span(detail::check_result(api::get_chars(string, &is_copy_)), static_cast<std::size_t>(size)),
		string_(string)
	{
	}

	jstring string_;
	jboolean is_copy_; // written during base class initialization: must not have an initializer

};

class string : public object<"java/lang/String", object<"java/lang/Comparable">>
{
public:

	static local_ref<string> new_string(std::span<const jchar> str)
	{
		return detail::check_result<string>(detail::env()->NewString(str.data(), static_cast<jsize>(str.size())));
	}

	static local_ref<string> new_string_utf(const char* buf)
	{
		return detail::check_result<string>(detail::env()->NewStringUTF(buf));
	}

	template <typename Char = jchar>
	jsize length() const
	{
		return detail::api::string<Char>::length(handle());
	}

	template <typename Char = jchar>
	string_chars<Char> chars() const
	{
		return string_chars<Char>(handle(), length<Char>());
	}

	template <typename Char = jchar>
	string_chars<Char> chars(jsize size) const
	{
		assert(size >= 0 && size <= length<Char>());
		return string_chars<Char>(handle(), size);
	}

	string_chars<jchar, true> critical_chars() const
	{
		return string_chars<jchar, true>(handle(), length());
	}

	string_chars<jchar, true> critical_chars(jsize size) const
	{
		assert(size >= 0 && size <= length());
		return string_chars<jchar, true>(handle(), size);
	}

	template <typename Char>
	void get_region(jsize start, jsize len, Char* buf) const
	{
		detail::api::string<Char>::get_region(handle(), start, len, buf);
		detail::check_exception();
	}

};

} // namespace scapix::jni

#endif // SCAPIX_JNI_STRING_H
