#include <type_traits>
#include <scapix/jni/type_traits.h>
#include <scapix/jni/signature.h>

// Not included: ref.h and array.h. Only declarations of ref and array are needed.

namespace jni = scapix::jni;

namespace {

using comparable = jni::object<"java/lang/Comparable">;
using number = jni::object<"java/lang/Number">;
using integer = jni::object<"java/lang/Integer", jni::object<>, number, comparable>;
using raw_integer = jni::object<"java/lang/Integer">;

template <typename From, typename To>
constexpr bool converts = jni::object_convertible_to<From, To>;

// Base classes, not derived classes. Same Java class, regardless of C++ type.

static_assert(converts<integer, number> && converts<integer, comparable> && converts<integer, jni::object<>>);
static_assert(!converts<number, integer> && !converts<jni::object<>, integer> && !converts<number, comparable>);
static_assert(converts<integer, raw_integer> && converts<raw_integer, integer>);

// Arrays are covariant, except arrays of primitives.

static_assert(converts<jni::array<integer>, jni::array<number>> && converts<jni::array<integer>, jni::array<comparable>>);
static_assert(converts<jni::array<integer>, jni::array<jni::object<>>> && converts<jni::array<integer>, jni::object<>>);
static_assert(converts<jni::array<jni::array<integer>>, jni::array<jni::array<number>>>);
static_assert(converts<jni::array<jni::array<jint>>, jni::array<jni::object<>>>);
static_assert(!converts<jni::array<number>, jni::array<integer>> && !converts<jni::object<>, jni::array<jni::object<>>>);
static_assert(converts<jni::array<jint>, jni::object<>> && !converts<jni::array<jint>, jni::array<jlong>> && !converts<jni::array<jint>, jni::array<jni::object<>>>);

// Array class specified by name.

static_assert(converts<jni::array<integer>, jni::object<"[Ljava/lang/Integer;">> && converts<jni::array<integer>, jni::object<"[Ljava/lang/Number;">>);
static_assert(converts<jni::object<"[Ljava/lang/Integer;">, jni::array<integer>> && !converts<jni::array<number>, jni::object<"[Ljava/lang/Integer;">>);

} // namespace
