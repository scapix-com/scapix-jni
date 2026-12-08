/*
	com/scapix/CppObject.java

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

package com.scapix;

public class CppObject
{
	// Owns reference to C++ object (std::shared_ptr), see scapix/jni/cpp_object.h.

	private long ptr;

	// Wrapper of existing C++ object is allocated from C++ without calling constructors (JNI AllocObject),
	// so wrapper classes must not have field initializers.
	// Nop: constructor of wrapper class which does not create C++ object, called by constructors of derived wrapper class.

	protected static final class Nop {}
	protected static final Nop nop = null;
	protected CppObject(Nop nop) {}

	// Called from C++.
	// Cleanup is registered first: if it fails, ptr stays unset (C++ still owns p).

	private void attach(long p)
	{
		new Release(this, p);
		ptr = p;
	}

	// Called on cleanup thread.

	private static native void release(long ptr);

	private static final class Release extends Cleanup
	{
		Release(CppObject wrapper, long p) { super(wrapper, p); }

		@Override
		void clean(long p) { CppObject.release(p); }
	}
}
