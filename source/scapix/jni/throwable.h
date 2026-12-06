/*
	scapix/jni/throwable.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_THROWABLE_H
#define SCAPIX_JNI_THROWABLE_H

#include <scapix/jni/object.h>

namespace scapix::jni {

class throwable : public object<"java/lang/Throwable">
{
public:

	jint set_pending() const
	{
		return detail::env()->Throw(handle());
	}

};

} // namespace scapix::jni

#endif // SCAPIX_JNI_THROWABLE_H
