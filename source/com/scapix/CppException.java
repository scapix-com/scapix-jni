/*
	com/scapix/CppException.java

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

package com.scapix;

public final class CppException extends java.lang.RuntimeException
{
	private long ptr;

	private CppException(long p) { ptr = p; }

	@SuppressWarnings({"deprecation","removal"})
	@Override
	protected native void finalize();

	@Override
	public native String getMessage();
}
