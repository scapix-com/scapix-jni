/*
	scapix/jni/detail/init.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_DETAIL_INIT_H
#define SCAPIX_JNI_DETAIL_INIT_H

#include <scapix/jni/native_method.h>
#include <scapix/jni/detail/exception.h>
#include <scapix/jni/cpp_exception.h>
#include <scapix/jni/cpp_object.h>
#include <scapix/jni/cpp_function.h>

#ifdef SCAPIX_JNI_CACHE_CLASS_LOADER
#include <scapix/jni/class_loader.h>
#endif

namespace scapix::jni::detail {

inline void init()
{
	#ifdef SCAPIX_JNI_CACHE_CLASS_LOADER
	class_loader::init(cpp_exception::class_name);
	#endif

	cpp_exception::native_methods::register_natives();
	cpp_exception_class = cpp_exception::class_object().handle();

	cpp_object::native_methods::register_natives();
	cpp_function::native_methods::register_natives();
}

} // namespace scapix::jni::detail

#endif // SCAPIX_JNI_DETAIL_INIT_H
