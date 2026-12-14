package com.scapix.test;

// Wraps C++ std::function: tests/source/function.cpp

final class StringPredicateImpl extends com.scapix.CppFunction implements StringPredicate
{
	private StringPredicateImpl() {}

	public native boolean test(String s);
}
