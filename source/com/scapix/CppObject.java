/*
	com/scapix/CppObject.java

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

package com.scapix;

public class CppObject
{
	private long ptr;

	@SuppressWarnings({"deprecation","removal"})
	@Override
	protected native void finalize();

	protected static final class Nop {}
	protected static final Nop nop = null;
	protected CppObject(Nop nop) {}
}
