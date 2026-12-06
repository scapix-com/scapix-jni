/*
	com/scapix/CppFunction.java

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

package com.scapix;

public class CppFunction
{
	private long ptr;

	@SuppressWarnings({"deprecation","removal"})
	@Override
	protected native void finalize();

	protected CppFunction(long p) { ptr = p; }
}
