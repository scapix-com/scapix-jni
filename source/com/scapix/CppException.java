/*
	com/scapix/CppException.java

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

package com.scapix;

public final class CppException extends java.lang.RuntimeException
{
	private long ptr;

	// Cleanup owns p once registered.

	private CppException(long p)
	{
		new Release(this, p);
		ptr = p;
	}

	@Override
	public native String getMessage();

	private static native void release(long ptr);

	private static final class Release extends Cleanup
	{
		Release(CppException exception, long p) { super(exception, p); }

		@Override
		void clean(long p) { CppException.release(p); }
	}
}
