package com.scapix.test;

// Native methods called by Java on a native thread, around DetachCurrentThread().

public final class DetachTest implements Thread.UncaughtExceptionHandler
{
	// JVM runs the uncaught exception handler in DetachCurrentThread() if an exception is pending.

	public static void installUncaughtHandler() { Thread.currentThread().setUncaughtExceptionHandler(new DetachTest()); }
	@Override public void uncaughtException(Thread t, Throwable e) { handled(); }
	private static native void handled();

	// DetachCurrentThread() from a native method called by Java: Java frames on the stack.

	public static int callDetach() { return detach(); }
	private static native int detach();
}
