/*
	scapix/jni/detail/config.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_DETAIL_CONFIG_H
#define SCAPIX_JNI_DETAIL_CONFIG_H

/*

SCAPIX_JNI_NOINLINE

Keeps slow path out of line, so fast path is small enough to be inlined everywhere.

*/

#if defined(_MSC_VER) && !defined(__clang__)
#define SCAPIX_JNI_NOINLINE __declspec(noinline)
#else
#define SCAPIX_JNI_NOINLINE __attribute__((noinline))
#endif

/*

SCAPIX_JNI_TRIVIAL_ABI

Clang: ref is passed and returned in registers, like raw jobject, despite its nontrivial destructor.
Destructor of by-value ref parameter runs in the callee when it returns (as always with Microsoft ABI),
instead of at the end of the caller's full-expression.

Define as empty to disable.

*/

#ifndef SCAPIX_JNI_TRIVIAL_ABI
#if defined(__has_cpp_attribute) && __has_cpp_attribute(clang::trivial_abi)
#define SCAPIX_JNI_TRIVIAL_ABI [[clang::trivial_abi]]
#else
#define SCAPIX_JNI_TRIVIAL_ABI
#endif
#endif

#endif // SCAPIX_JNI_DETAIL_CONFIG_H
