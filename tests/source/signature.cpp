#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <scapix/jni/signature.h>
#include <scapix/jni/array.h>
#include <scapix/jni/string.h>
#include <scapix/jni/generics.h>

namespace jni = scapix::jni;

namespace {

template <typename T>
constexpr std::string_view sig = jni::signature_v<T>;

template <typename T>
constexpr std::string_view name = jni::class_name_v<T>;

using integer = jni::object<"java/lang/Integer">;

// generated class: incomplete, known only by object_traits
class incomplete;

} // namespace

template <>
struct scapix::jni::object_traits<incomplete>
{
	static constexpr scapix::fixed_string class_name = "com/example/Incomplete";
	using base_classes = std::tuple<jni::object<>>;
};

static_assert(sig<incomplete> == "Lcom/example/Incomplete;");
static_assert(sig<jni::array<incomplete>> == "[Lcom/example/Incomplete;");
static_assert(sig<jni::parameterized<incomplete, integer>> == "Lcom/example/Incomplete;");

static_assert(sig<void> == "V");
static_assert(sig<jint> == "I");
static_assert(sig<jni::object<>> == "Ljava/lang/Object;");
static_assert(sig<jni::string> == "Ljava/lang/String;");

static_assert(name<jni::array<jint>> == "[I");
static_assert(name<jni::array<jni::string>> == "[Ljava/lang/String;");
static_assert(sig<jni::array<jint>> == "[I");
static_assert(sig<jni::array<jni::string>> == "[Ljava/lang/String;");
static_assert(sig<jni::array<jni::array<jdouble>>> == "[[D");

static_assert(sig<jni::erased<jni::string>> == "Ljava/lang/Object;");
static_assert(sig<jni::parameterized<jni::object<"java/util/List">, integer>> == "Ljava/util/List;");

static_assert(sig<jni::array<jni::string>(jint, integer)> == "(ILjava/lang/Integer;)[Ljava/lang/String;");
static_assert(sig<void(jni::erased<jni::string>, jni::string)> == "(Ljava/lang/Object;Ljava/lang/String;)V");
static_assert(sig<jni::array<jni::erased<integer, jni::object<"java/lang/Number">>>()> == "()[Ljava/lang/Number;");
static_assert(sig<incomplete(incomplete, jni::array<incomplete>)> == "(Lcom/example/Incomplete;[Lcom/example/Incomplete;)Lcom/example/Incomplete;");

// Method signature uses Java types only.

static_assert(jni::method_type<jni::string(jint, jni::erased<integer>)>);
static_assert(jni::method_type<void()>);
static_assert(!jni::method_type<jni::ref<jni::string>()>);
static_assert(!jni::method_type<void(jni::ref<jni::string>)>);
static_assert(!jni::method_type<void(jni::local_ref<>)>);
static_assert(!jni::method_type<std::string()>);
static_assert(!jni::method_type<jstring()>);
static_assert(!jni::method_type<jint>);

static_assert(jni::init_method_type<void(jni::string)>);
static_assert(!jni::init_method_type<void(jni::ref<jni::string>)>);
static_assert(!jni::init_method_type<jint()>);

// Java type <-> JNI value type: arguments are borrowed, results are owned.

template <typename Java, typename Param, typename Return>
constexpr bool same_value_type =
	std::is_same_v<jni::param_t<Java>, Param> && std::is_same_v<jni::java_t<Param>, Java> &&
	std::is_same_v<jni::return_t<Java>, Return> && std::is_same_v<jni::java_t<Return>, Java>;

static_assert(same_value_type<jint, jint, jint>);
static_assert(same_value_type<jni::string, jni::ref<jni::string>, jni::local_ref<jni::string>>);
static_assert(same_value_type<incomplete, jni::ref<incomplete>, jni::local_ref<incomplete>>);
static_assert(same_value_type<jni::array<jni::string>, jni::ref<jni::array<jni::string>>, jni::local_ref<jni::array<jni::string>>>);

static_assert(std::is_same_v<jni::return_t<void>, void> && std::is_same_v<jni::java_t<void>, void>);
static_assert(std::is_same_v<jni::java_t<jni::global_ref<jni::string>>, jni::string>);

static_assert(std::is_same_v<jni::function_t<jni::string(jint, integer)>, jni::local_ref<jni::string>(jint, jni::ref<integer>)>);
static_assert(std::is_same_v<jni::java_t<jni::local_ref<jni::string>(jint, jni::ref<integer>)>, jni::string(jint, integer)>);

// Erasure is only a part of signature, not of value type.

static_assert(std::is_same_v<jni::param_t<jni::erased<jni::string>>, jni::ref<jni::string>>);
static_assert(std::is_same_v<jni::return_t<jni::erased<jni::string>>, jni::local_ref<jni::string>>);
static_assert(std::is_same_v<jni::return_t<jni::array<jni::erased<jni::string>>>, jni::local_ref<jni::array<jni::string>>>);
