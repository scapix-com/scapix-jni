package com.scapix.test;

// Functional interface with reference parameter, converted from std::function: tests/source/function.cpp

@FunctionalInterface
public interface StringPredicate
{
	boolean test(String s);
}
