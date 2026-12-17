/*
	scapix/jni/string.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

// outside of include guard
#include <scapix/jni/detail/object_impl.h>

#ifndef SCAPIX_JNI_STRING_H
#define SCAPIX_JNI_STRING_H

#include <cassert>
#include <cstddef>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string>
#include <scapix/jni/object.h>
#include <scapix/jni/detail/api/string.h>
#include <scapix/jni/detail/size.h>
#include <scapix/jni/config.h>

namespace scapix::jni {

// View of string characters: std::span, released on destruction.
// Does not keep the string alive.
// Char is jchar (UTF-16) or char (JNI modified UTF-8).

template <typename Char, bool Critical = false>
class SCAPIX_JNI_GSL_OWNER(Char) string_chars : public std::span<const Char>
{
	using span = std::span<const Char>;
	using api = detail::api::string_chars<Char, Critical>;

public:

	// Move leaves other empty: chars are released once.

	string_chars(string_chars&& other) noexcept :
		span(static_cast<const span&>(other)),
		string_(other.string_),
		is_copy_(other.is_copy_)
	{
		other.span::operator=(span());
	}

	string_chars& operator=(string_chars&& other) noexcept
	{
		if (this != &other)
		{
			release();
			span::operator=(static_cast<const span&>(other));
			string_ = other.string_;
			is_copy_ = other.is_copy_;
			other.span::operator=(span());
		}

		return *this;
	}

	~string_chars() { release(); }

	const Char& at(std::size_t pos) const
	{
		if (pos >= this->size())
			throw std::out_of_range("scapix::jni::string_chars::at");

		return (*this)[pos];
	}

	bool is_copy() const { return is_copy_; }

	// After a call to release() this is an empty span.

	void release()
	{
		if (this->data())
		{
			api::release(string_, this->data());
			span::operator=(span());
		}
	}

private:

	friend class string;

	string_chars(jstring string, jsize size) :
		span(detail::check_result(api::get(string, &is_copy_)), static_cast<std::size_t>(size)),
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
		return detail::check_result<string>(detail::env()->NewString(str.data(), detail::to_jsize(str.size())));
	}

	static local_ref<string> new_string_utf(const char* buf)
	{
		return detail::check_result<string>(detail::env()->NewStringUTF(buf));
	}

	// UTF-16 code units.

	jsize length() const
	{
		return detail::env()->GetStringLength(handle());
	}

	// Bytes in modified UTF-8.

	jsize utf_length() const
	{
		return detail::env()->GetStringUTFLength(handle());
	}

	string_chars<jchar> chars() const
	{
		return string_chars<jchar>(handle(), length());
	}

	string_chars<jchar> chars(jsize size) const
	{
		assert(size >= 0 && size <= length());
		return string_chars<jchar>(handle(), size);
	}

	string_chars<char> utf_chars() const
	{
		return string_chars<char>(handle(), utf_length());
	}

	string_chars<char> utf_chars(jsize size) const
	{
		assert(size >= 0 && size <= utf_length());
		return string_chars<char>(handle(), size);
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

	// Copy buf.size() characters, starting at start, from the string to buf.

	void get_region(jsize start, std::span<jchar> buf) const
	{
		detail::env()->GetStringRegion(handle(), start, detail::to_jsize(buf.size()), buf.data());
		detail::check_exception();
	}

	// Copy len characters, starting at start, from the string to buf in modified UTF-8 (up to 3 bytes each).
	// buf.size() must be at least 3 * len + 1. Returns the bytes written.

	std::span<char> get_utf_region(jsize start, jsize len, std::span<char> buf) const
	{
		// Each character is at least 1 byte, and modified UTF-8 has no zero bytes:
		// with buf zero filled after len, written bytes end at the first zero after len.

		if (len >= 0)
		{
			if (buf.size() < 3 * static_cast<std::size_t>(len) + 1)
				throw std::length_error("scapix::jni::string::get_utf_region");

			std::memset(buf.data() + len, 0, 2 * static_cast<std::size_t>(len) + 1);
		}

		detail::env()->GetStringUTFRegion(handle(), start, len, buf.data());
		detail::check_exception();

		return buf.first(static_cast<std::size_t>(len) + std::strlen(buf.data() + len));
	}

	// Whole string in modified UTF-8.

	std::string utf_string() const
	{
		std::string str(static_cast<std::size_t>(utf_length()), char());

		// Terminating null, if written, goes to str[str.size()], which std::string allows.

		detail::env()->GetStringUTFRegion(handle(), 0, length(), str.data());
		detail::check_exception();

		return str;
	}

};

} // namespace scapix::jni

#endif // SCAPIX_JNI_STRING_H
