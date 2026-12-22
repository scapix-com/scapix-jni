package com.scapix.test;

// Wraps C++ std::function: tests/source/function.cpp

final class TransformImpl<T> extends com.scapix.CppFunction implements Transform<T>
{
	private TransformImpl() {}

	public native T apply(T v);
}
