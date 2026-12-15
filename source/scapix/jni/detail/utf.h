/*
	scapix/jni/detail/utf.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_DETAIL_UTF_H
#define SCAPIX_JNI_DETAIL_UTF_H

#include <cstddef>
#include <span>
#include <string_view>
#include <jni.h>

namespace scapix::jni::detail {

// UTF-16 (Java) <-> UTF-8 (C++) transcoding.
// Ill-formed input (unpaired surrogates, invalid UTF-8) is replaced with U+FFFD,
// once per maximal subpart of ill-formed UTF-8 sequence (as Unicode recommends).

constexpr bool is_high_surrogate(jchar c) noexcept { return c >= 0xD800 && c <= 0xDBFF; }
constexpr bool is_low_surrogate(jchar c) noexcept { return c >= 0xDC00 && c <= 0xDFFF; }
constexpr bool is_surrogate(jchar c) noexcept { return c >= 0xD800 && c <= 0xDFFF; }

// Decode code point at in[i], advance i past it.

constexpr char32_t decode_utf16(std::span<const jchar> in, std::size_t& i) noexcept
{
	const jchar c = in[i++];

	if (is_high_surrogate(c) && i < in.size() && is_low_surrogate(in[i]))
		return 0x10000 + ((c - 0xD800u) << 10) + (in[i++] - 0xDC00u);

	return is_surrogate(c) ? 0xFFFD : c;
}

constexpr char32_t decode_utf8(std::string_view in, std::size_t& i) noexcept
{
	const auto c = static_cast<unsigned char>(in[i++]);

	if (c < 0x80)
		return c;

	if (c < 0xC2 || c > 0xF4)
		return 0xFFFD;

	// Valid range of first continuation byte excludes overlong forms, surrogates and code points above U+10FFFF.

	std::size_t tail = c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
	unsigned char lo = c == 0xE0 ? 0xA0 : c == 0xF0 ? 0x90 : 0x80;
	unsigned char hi = c == 0xED ? 0x9F : c == 0xF4 ? 0x8F : 0xBF;
	char32_t code_point = c & (0x3F >> tail);

	for (; tail > 0; --tail, ++i, lo = 0x80, hi = 0xBF)
	{
		const auto t = static_cast<unsigned char>(i < in.size() ? in[i] : 0);

		if (t < lo || t > hi)
			return 0xFFFD;

		code_point = (code_point << 6) | (t & 0x3F);
	}

	return code_point;
}

// UTF-16 to UTF-8: writes at most 3 * in.size() chars, returns end of output.

constexpr char* utf16_to_utf8(std::span<const jchar> in, char* out) noexcept
{
	constexpr unsigned char lead[] = { 0x00, 0xC0, 0xE0, 0xF0 };

	for (std::size_t i = 0; i < in.size();)
	{
		const char32_t c = decode_utf16(in, i);
		std::size_t tail = c < 0x80 ? 0 : c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;

		*out++ = static_cast<char>(lead[tail] | (c >> 6 * tail));

		while (tail--)
			*out++ = static_cast<char>(0x80 | ((c >> 6 * tail) & 0x3F));
	}

	return out;
}

// UTF-8 to UTF-16: writes at most in.size() jchars, returns end of output.

constexpr jchar* utf8_to_utf16(std::string_view in, jchar* out) noexcept
{
	for (std::size_t i = 0; i < in.size();)
	{
		char32_t c = decode_utf8(in, i);

		if (c >= 0x10000)
		{
			c -= 0x10000;
			*out++ = static_cast<jchar>(0xD800 + (c >> 10));
			c = 0xDC00 + (c & 0x3FF);
		}

		*out++ = static_cast<jchar>(c);
	}

	return out;
}

} // namespace scapix::jni::detail

#endif // SCAPIX_JNI_DETAIL_UTF_H
