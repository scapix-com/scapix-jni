/*
	Dangling diagnostics of SCAPIX_JNI_LIFETIMEBOUND and SCAPIX_JNI_GSL_OWNER.

	Compiled, not run (see CMakeLists.txt): the build fails when a diagnostic is missed,
	or reported where it is not expected (false positive).

	Each line comment names the warnings expected on its line:
	Clang (checked by -verify): warning containing the text in double braces.
	MSVC /analyze (checked by check_analyze.cmake): warning number after msvc-warning.

	Any other Clang warning, or MSVC lifetime warning (C26815, C26816), fails the build.
*/

#include <span>
#include <utility>
#include <scapix/jni/object.h>
#include <scapix/jni/string.h>
#include <scapix/jni/array.h>
#include <scapix/jni/cast.h>
#include <scapix/jni/range.h>

namespace jni = scapix::jni;

// Declared, not defined: never linked.

// Base class declared: required by jni::range().
using array_list = jni::object<"java/util/ArrayList", jni::java_lang_iterable>;

jni::local_ref<jni::string> make_string();
jni::local_ref<jni::object<>> make_object();
jni::local_ref<jni::array<jint>> make_array();

void take(jni::ref<jni::string>);
void take_object(jni::ref<>);
void take_handle(jstring);

// Dangling: diagnosed.

namespace dangling {

jstring handle_of_local()
{
	jni::local_ref<jni::string> s = make_string();
	return s.handle(); // expected-warning {{local variable 's' returned}} msvc-warning C26816
}

jstring handle_of_global()
{
	jni::global_ref<jni::string> s = make_string();
	return s.handle(); // expected-warning {{local variable 's' returned}} msvc-warning C26816
}

// By-value ref<> parameter owns the reference when a temporary is passed to it.

jstring handle_of_parameter(jni::ref<jni::string> s)
{
	return s.handle(); // expected-warning {{parameter 's' returned}} msvc-warning C26816
}

void handle_of_temporary()
{
	jstring h = make_string().handle(); // expected-warning {{temporary whose address is used as value of local variable 'h'}} msvc-warning C26815
	take_handle(h);
}

jni::string get_of_local()
{
	jni::local_ref<jni::string> s = make_string();
	return s.get(); // expected-warning {{local variable 's' returned}} msvc-warning C26816
}

void get_of_temporary()
{
	jni::string o = make_string().get(); // expected-warning {{temporary whose address is used as value of local variable 'o'}} msvc-warning C26815
	(void)o;
}

jni::string dereference_of_local()
{
	jni::local_ref<jni::string> s = make_string();
	return *s; // expected-warning {{local variable 's' returned}} msvc-warning C26816
}

void dereference_of_temporary()
{
	jni::string o = *make_string(); // expected-warning {{temporary whose address is used as value of local variable 'o'}} msvc-warning C26815
	(void)o;
}

jni::ref<jni::string> copy_of_local()
{
	jni::local_ref<jni::string> s = make_string();
	return jni::ref<jni::string>(s); // expected-warning {{local variable 's' returned}} msvc-warning C26816
}

jni::ref<> converting_copy_of_local()
{
	jni::local_ref<jni::string> s = make_string();
	return jni::ref<>(s); // expected-warning {{local variable 's' returned}} msvc-warning C26816
}

// MSVC: not diagnosed.

jni::ref<jni::string> copy_of_parameter(jni::ref<jni::string> s)
{
	return jni::ref<jni::string>(s); // expected-warning {{parameter 's' returned}}
}

jni::ref<jni::string> static_pointer_cast_of_local()
{
	jni::local_ref<jni::object<>> o = make_object();
	return jni::static_pointer_cast<jni::string>(o); // expected-warning {{local variable 'o' returned}} msvc-warning C26816
}

jni::ref<jni::string> dynamic_pointer_cast_of_local()
{
	jni::local_ref<jni::object<>> o = make_object();
	return jni::dynamic_pointer_cast<jni::string>(o); // expected-warning {{local variable 'o' returned}} msvc-warning C26816
}

jni::ref<jni::raw_object<jni::string>> raw_of_local()
{
	jni::local_ref<jni::string> s = make_string();
	return jni::raw(s); // expected-warning {{local variable 's' returned}} msvc-warning C26816
}

// gsl::Owner: Clang only (-Wdangling-gsl).

void span_of_temporary_elements()
{
	std::span<const jint> s = make_array()->elements(); // expected-warning {{object backing the pointer will be destroyed}}
	(void)s;
}

void span_of_temporary_chars()
{
	std::span<const jchar> s = make_string()->chars(); // expected-warning {{object backing the pointer will be destroyed}}
	(void)s;
}

} // namespace dangling

// Not dangling: not diagnosed.

namespace valid {

// Implicit move: returned ref owns the reference.

jni::ref<jni::string> return_local()
{
	jni::local_ref<jni::string> s = make_string();
	return s;
}

jni::ref<> return_local_converted()
{
	jni::local_ref<jni::string> s = make_string();
	return s;
}

jstring release_local()
{
	jni::local_ref<jni::string> s = make_string();
	return s.release();
}

// Borrowed from caller.

jni::ref<jni::string> copy_of_reference_parameter(const jni::ref<jni::string>& s)
{
	return s;
}

jstring handle_of_reference_parameter(const jni::local_ref<jni::string>& s)
{
	return s.handle();
}

jni::ref<jni::string> static_pointer_cast_of_reference_parameter(const jni::local_ref<jni::object<>>& o)
{
	return jni::static_pointer_cast<jni::string>(o);
}

jni::ref<jni::string> dynamic_pointer_cast_of_reference_parameter(const jni::local_ref<jni::object<>>& o)
{
	return jni::dynamic_pointer_cast<jni::string>(o);
}

jni::ref<jni::raw_object<jni::string>> raw_of_reference_parameter(const jni::local_ref<jni::string>& s)
{
	return jni::raw(s);
}

struct holder
{
	jni::global_ref<jni::string> s;

	jni::ref<jni::string> get() const { return s; }
	jstring handle() const { return s.handle(); }
};

jni::ref<jni::string> member_of_reference_parameter(const holder& h)
{
	return h.get();
}

// Moved: result owns the reference.

jni::ref<jni::string> static_pointer_cast_moved()
{
	jni::local_ref<jni::object<>> o = make_object();
	return jni::static_pointer_cast<jni::string>(std::move(o));
}

jni::ref<jni::string> dynamic_pointer_cast_moved()
{
	jni::local_ref<jni::object<>> o = make_object();
	return jni::dynamic_pointer_cast<jni::string>(std::move(o));
}

jni::ref<jni::raw_object<jni::string>> raw_moved()
{
	jni::local_ref<jni::string> s = make_string();
	return jni::raw(std::move(s));
}

jni::ref<jni::string> static_pointer_cast_of_temporary()
{
	return jni::static_pointer_cast<jni::string>(make_object());
}

// Used while the owner is alive.

void borrow_from_local()
{
	jni::local_ref<jni::string> s = make_string();
	jni::ref<jni::string> r = s;
	jni::ref<> o = s;
	jni::string g = s.get();
	jni::string d = *s;

	take(r);
	take_object(o);
	(void)g.length();
	(void)d.length();
	take_handle(s.handle());
}

void borrow_from_temporary_in_full_expression()
{
	take(make_string());
	take_object(make_string());
	take_handle(make_string().handle());
	(void)make_string().get().length();
	(void)(*make_string()).length();
	(void)make_string()->length();
}

void casts_of_local()
{
	jni::local_ref<jni::object<>> o = make_object();

	take(jni::static_pointer_cast<jni::string>(o));
	take(jni::dynamic_pointer_cast<jni::string>(o));
	(void)jni::raw(o)->is_instance_of<jni::string>();
}

void assign_from_local()
{
	jni::local_ref<jni::string> s = make_string();
	jni::ref<jni::string> r;
	r = s;
	take(r);
}

jint span_of_local_elements()
{
	auto e = make_array()->elements();
	std::span<const jint> s = e;
	return s[0];
}

jint span_in_full_expression()
{
	return make_array()->elements()[0] + static_cast<jint>(make_string()->chars().size());
}

// Range-for keeps the temporary alive.

jint range_for_elements()
{
	jint sum = 0;

	for (jint i : make_array()->elements())
		sum += i;

	return sum;
}

// MSVC: false positive (C26815), if range_iterator::operator* is lifetimebound.

void range_for(jni::ref<array_list> list)
{
	for (jni::ref<jni::string> s : jni::range<jni::string>(list))
		take(s);

	for (auto s : jni::range<jni::string>(list))
		take(s);
}

} // namespace valid
