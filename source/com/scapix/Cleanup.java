/*
	com/scapix/Cleanup.java

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

package com.scapix;

import java.lang.ref.PhantomReference;
import java.lang.ref.ReferenceQueue;

// Releases C++ part of a Java object after it is garbage collected,
// on a single daemon thread. Subclasses call native release().

abstract class Cleanup extends PhantomReference<Object>
{
	private static final ReferenceQueue<Object> queue = new ReferenceQueue<Object>();

	// Phantom references must stay reachable until enqueued: pending cleanups
	// form an intrusive doubly linked list (no extra allocation), sentinel is its head.

	private static final Cleanup pending = new Cleanup() { @Override void clean(long ptr) {} };

	static
	{
		Thread thread = new Thread(new Runnable() { public void run() { process(); } }, "scapix-cleanup");
		thread.setDaemon(true);
		thread.start();
	}

	private final long ptr;
	private Cleanup prev;
	private Cleanup next;

	// Sentinel.

	private Cleanup()
	{
		super(null, null);
		ptr = 0;
		prev = this;
		next = this;
	}

	// May be called from C++ holding its locks: clean() never runs with the list locked.

	Cleanup(Object object, long ptr)
	{
		super(object, queue);
		this.ptr = ptr;

		synchronized (pending)
		{
			prev = pending;
			next = pending.next;
			pending.next.prev = this;
			pending.next = this;
		}
	}

	// Releases ptr, on cleanup thread.

	abstract void clean(long ptr);

	private static void process()
	{
		for (;;)
		{
			try
			{
				Cleanup cleanup = (Cleanup)queue.remove();

				synchronized (pending)
				{
					cleanup.prev.next = cleanup.next;
					cleanup.next.prev = cleanup.prev;
					cleanup.prev = null;
					cleanup.next = null;
				}

				cleanup.clean(cleanup.ptr);
			}
			catch (Throwable e)
			{
			}
		}
	}
}
