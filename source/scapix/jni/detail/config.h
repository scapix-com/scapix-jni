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

/*

SCAPIX_JNI_LIFETIMEBOUND

Result borrows from the annotated parameter (or from *this, after member function declarator),
so result outliving it is diagnosed:

	return s.handle(); // local_ref s: use release()

Clang: -Wdangling, -Wreturn-stack-address, -Wdangling-field (enabled by default).
MSVC: C26815, C26816, with /analyze /analyze:plugin EspXEngine.dll.

Used where non-owning ref or raw handle borrows the handle of a ref that may own it
(ref<> may own too: by-value ref<> parameter owns a temporary passed to it).

Define as empty to disable.

*/

#ifndef SCAPIX_JNI_LIFETIMEBOUND
#if defined(__has_cpp_attribute) && __has_cpp_attribute(clang::lifetimebound)
#define SCAPIX_JNI_LIFETIMEBOUND [[clang::lifetimebound]]
#elif defined(__has_cpp_attribute) && __has_cpp_attribute(msvc::lifetimebound)
#define SCAPIX_JNI_LIFETIMEBOUND [[msvc::lifetimebound]]
#else
#define SCAPIX_JNI_LIFETIMEBOUND
#endif
#endif

/*

SCAPIX_JNI_GSL_OWNER(T)

Clang: views released on destruction (array_elements, string_chars) are owners of their elements,
so std::span made from a temporary one is diagnosed (-Wdangling-gsl):

	std::span<const jint> s = arr->elements(); // released at the end of the full-expression

Define as empty to disable.

*/

#ifndef SCAPIX_JNI_GSL_OWNER
#if defined(__has_cpp_attribute) && __has_cpp_attribute(gsl::Owner)
#define SCAPIX_JNI_GSL_OWNER(T) [[gsl::Owner(T)]]
#else
#define SCAPIX_JNI_GSL_OWNER(T)
#endif
#endif

/*

SCAPIX_JNI_PATH_LIST_SEPARATOR

Separator of path list entries (java.io.File.pathSeparator): java.class.path, java.library.path, etc.
String literal:

	"-Djava.class.path=" "a.jar" SCAPIX_JNI_PATH_LIST_SEPARATOR "b.jar"

Cygwin uses Windows JVM, but does not define _WIN32.

*/

#if defined(_WIN32) || defined(__CYGWIN__)
#define SCAPIX_JNI_PATH_LIST_SEPARATOR ";"
#else
#define SCAPIX_JNI_PATH_LIST_SEPARATOR ":"
#endif

// Deprecated: use SCAPIX_JNI_PATH_LIST_SEPARATOR.
// Use is diagnosed by Clang (-Wdeprecated-pragma) and MSVC (C4995, level 3).

#define SCAPIX_JNI_CLASS_PATH_SEPARATOR SCAPIX_JNI_PATH_LIST_SEPARATOR

#if defined(__clang__)
#if __has_warning("-Wdeprecated-pragma")
#pragma clang deprecated(SCAPIX_JNI_CLASS_PATH_SEPARATOR, "use SCAPIX_JNI_PATH_LIST_SEPARATOR")
#endif
#elif defined(_MSC_VER)
#pragma deprecated("SCAPIX_JNI_CLASS_PATH_SEPARATOR")
#endif

#endif // SCAPIX_JNI_DETAIL_CONFIG_H
