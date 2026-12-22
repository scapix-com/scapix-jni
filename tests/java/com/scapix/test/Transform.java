package com.scapix.test;

// Generic functional interface converted to/from std::function: tests/source/function.cpp

@FunctionalInterface
public interface Transform<T>
{
	T apply(T v);

	static Transform<String> twice() { return v -> v + v; }
	static String applyString(Transform<String> t, String v) { return t.apply(v); }
}
