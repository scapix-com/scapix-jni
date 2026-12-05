/*
	scapix/jni/detail/init.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_DETAIL_INIT_H
#define SCAPIX_JNI_DETAIL_INIT_H

#include <scapix/jni/native_method.h>
#include <scapix/jni/detail/exception.h>
#include <scapix/jni/bridge/native_exception.h>
#include <scapix/jni/bridge/bridge.h>
#include <scapix/jni/bridge/function.h>

#ifdef SCAPIX_JNI_CACHE_CLASS_LOADER
#include <scapix/jni/class_loader.h>
#endif

namespace scapix::jni::detail {

inline void init()
{
	#ifdef SCAPIX_JNI_CACHE_CLASS_LOADER
	class_loader::init(bridge::native_exception::class_name);
	#endif

	bridge::native_exception::native_methods::register_();
	native_exception_class = bridge::native_exception::class_object().handle();

	bridge::bridge_::native_methods::register_();
	bridge::function::native_methods::register_();
}

} // namespace scapix::jni::detail

#endif // SCAPIX_JNI_DETAIL_INIT_H
