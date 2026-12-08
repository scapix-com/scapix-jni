/*
	com/scapix/CppFunction.java

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

package com.scapix;

public class CppFunction
{
	private long ptr;

	// Allocated from C++ without calling constructors (JNI AllocObject), then attached,
	// so subclasses must not have field initializers.
	// Subclass declares private constructor: it is never called, Java can not create unattached object.

	protected CppFunction() {}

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
		Release(CppFunction function, long p) { super(function, p); }

		@Override
		void clean(long p) { CppFunction.release(p); }
	}
}
