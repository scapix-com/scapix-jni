// Library headers compile after <windows.h>, which defines min() and max() macros (unless NOMINMAX is defined).

#ifdef _WIN32

#undef NOMINMAX
#include <windows.h>

#ifndef max
#error "windows.h is expected to define max() macro"
#endif

#include <scapix/jni/vm.h>
#include <scapix/jni/weak_map.h>
#include <scapix/jni/local_frame.h>
#include <scapix/jni/monitor.h>
#include <scapix/jni/range.h>
#include <scapix/jni/convert.h>
#include <scapix/jni/compare.h>
#include <scapix/jni/native_method.h>
#include <scapix/jni/cpp_object.h>
#include <scapix/jni/cpp_function.h>
#include <scapix/jni/java_exception.h>

#endif // _WIN32
