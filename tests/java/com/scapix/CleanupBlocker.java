package com.scapix;

import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

// Blocks the cleanup thread, so garbage collected objects stay pending cleanup: tests/source/cpp_object.cpp

public final class CleanupBlocker
{
	private static volatile CountDownLatch blocked;
	private static volatile CountDownLatch released;

	private CleanupBlocker() {}

	// Registers cleanup that blocks the cleanup thread until unblock().

	public static void block()
	{
		blocked = new CountDownLatch(1);
		released = new CountDownLatch(1);
		new Blocker(new Object());
	}

	public static boolean awaitBlocked(long millis) throws InterruptedException
	{
		return blocked.await(millis, TimeUnit.MILLISECONDS);
	}

	public static void unblock()
	{
		released.countDown();
	}

	private static final class Blocker extends Cleanup
	{
		Blocker(Object object) { super(object, 0); }

		@Override
		void clean(long ptr)
		{
			blocked.countDown();

			try
			{
				released.await();
			}
			catch (InterruptedException e)
			{
			}
		}
	}
}
