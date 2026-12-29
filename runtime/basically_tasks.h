// What the bridges for std.signal, and the tests, use of tasks

#pragma once

#include <cstdint>

namespace basically_runtime {
	// Waits until ready gives true, the token is cancelled, or the time, of the
	// steady clock.  A null token never is.  The pool is told that the thread is
	// blocked.  Whatever changes what ready looks at then calls wake_waiters
	void wait_for_event( void *token, std::int64_t time, bool ( *ready )( void * ), void *context );
	void wake_waiters( );
	// Something other than the program's threads can cancel the token, so a
	// thread that waits for that is not stuck
	void cancelled_externally( void *token );
} // namespace basically_runtime
