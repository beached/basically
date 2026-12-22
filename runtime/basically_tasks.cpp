// Tasks: a pool of threads that runs the callables given to std.task.Run.
//
// A task is one block of memory.  This file owns its header, and the compiler
// what follows: the callable, and the result or error it gives.  entry, which
// the compiler writes, does what needs their types.
//
// Two things refer to a task, so it is freed when both are done with it: the
// queue, until a thread takes it out, and the Task object that owns it.

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <new>
#include <system_error>
#include <thread>

#define BASICALLY_EXPORT extern "C" __attribute__( ( visibility( "default" ) ) )

namespace {
	// What entry is asked to do.  The compiler's task_new uses the same numbers
	enum class operation : std::int32_t {
		// Calls the callable, keeps its result or error, and destroys the callable
		run = 0,
		// Destroys the callable, which was never called
		abandon = 1,
		// Destroys the result or error, which nothing took
		discard = 2
	};
	using entry_function = void ( * )( void *block, std::int32_t op );

	// The state is a phase, and whether the owner has let go of the task
	constexpr std::uint32_t queued = 0;
	constexpr std::uint32_t started = 1;
	constexpr std::uint32_t done = 2;
	constexpr std::uint32_t phase_mask = 3;
	constexpr std::uint32_t detached = 4;

	struct task {
		entry_function entry;
		std::size_t align;
		std::atomic<std::uint32_t> state{ queued };
		std::atomic<std::uint32_t> references{ 2 };
	};

	// The block is right after the header, which keeps it aligned
	std::size_t header_size( std::size_t align ) {
		return ( sizeof( task ) + align - 1 ) / align * align;
	}

	void *block_of( task *t ) {
		return reinterpret_cast<std::byte *>( t ) + header_size( t->align );
	}

	void call( task *t, operation op ) {
		t->entry( block_of( t ), static_cast<std::int32_t>( op ) );
	}

	void release( task *t ) {
		if( t->references.fetch_sub( 1, std::memory_order_acq_rel ) == 1 ) {
			auto const align = std::align_val_t{ t->align };
			t->~task( );
			::operator delete( static_cast<void *>( t ), align );
		}
	}

	// Only one thread can start a task: one of the pool, or one that waits for it
	bool claim( task *t ) {
		auto state = t->state.load( std::memory_order_acquire );
		while( ( state & phase_mask ) == queued ) {
			if( t->state.compare_exchange_weak( state, state | started, std::memory_order_acq_rel,
			                                    std::memory_order_acquire ) ) {
				return true;
			}
		}
		return false;
	}

	// The caller claimed it, and has a reference to it
	void run( task *t ) {
		call( t, operation::run );
		auto const before = t->state.fetch_add( done - started, std::memory_order_acq_rel );
		if( ( before & detached ) != 0 ) {
			call( t, operation::discard );
		} else {
			t->state.notify_all( );
		}
	}

	void wait_until_done( task *t ) {
		auto state = t->state.load( std::memory_order_acquire );
		while( ( state & phase_mask ) != done ) {
			t->state.wait( state, std::memory_order_acquire );
			state = t->state.load( std::memory_order_acquire );
		}
	}

	class pool {
		std::mutex m_mutex{ };
		std::condition_variable m_added{ };
		std::deque<task *> m_queue{ };
		std::size_t m_threads = 0;
		std::size_t m_idle = 0;
		std::size_t const m_limit = std::max<std::size_t>( 1, std::thread::hardware_concurrency( ) );

		void work( ) {
			auto lock = std::unique_lock( m_mutex );
			while( true ) {
				while( m_queue.empty( ) ) {
					++m_idle;
					m_added.wait( lock );
					--m_idle;
				}
				auto *t = m_queue.front( );
				m_queue.pop_front( );
				lock.unlock( );
				if( claim( t ) ) {
					run( t );
				}
				release( t );
				lock.lock( );
			}
		}

	public:
		// Threads are only made when there is work that no idle one can take.
		// The system may not make one.  A task still runs then, in the thread that
		// waits for it
		void add( task *t ) {
			auto const lock = std::lock_guard( m_mutex );
			m_queue.push_back( t );
			if( m_queue.size( ) > m_idle and m_threads < m_limit ) {
				try {
					std::thread( [this] { work( ); } ).detach( );
					++m_threads;
				} catch( std::system_error const & ) {
					// The ones there are do the work
				}
			}
			m_added.notify_one( );
		}

		bool has_threads( ) {
			auto const lock = std::lock_guard( m_mutex );
			return m_threads > 0;
		}
	};

	// Never destroyed, as its threads can still run while the program exits
	pool &the_pool( ) {
		static auto *const result = new pool( );
		return *result;
	}
} // namespace

// Memory for a task whose callable, and result or error, take size bytes.  The
// compiler makes the callable in its block, then starts it
BASICALLY_EXPORT void *basically_task_new( entry_function entry, std::int64_t size, std::int64_t align ) {
	auto const alignment =
	  std::max( { static_cast<std::size_t>( align ), alignof( task ), std::size_t{ 16 } } );
	auto *memory = ::operator new( header_size( alignment ) + static_cast<std::size_t>( size ),
	                               std::align_val_t{ alignment } );
	return ::new( memory ) task{ entry, alignment };
}

BASICALLY_EXPORT void *basically_task_block( void *handle ) {
	return block_of( static_cast<task *>( handle ) );
}

BASICALLY_EXPORT void basically_task_start( void *handle ) {
	the_pool( ).add( static_cast<task *>( handle ) );
}

// Returns when the task is done.  When no thread has started it yet this one
// runs it, so a task that waits for others never needs a free thread
BASICALLY_EXPORT void basically_task_wait( void *handle ) {
	auto *t = static_cast<task *>( handle );
	if( claim( t ) ) {
		run( t );
	} else {
		wait_until_done( t );
	}
}

// Its owner has taken the result or error
BASICALLY_EXPORT void basically_task_free( void *handle ) {
	release( static_cast<task *>( handle ) );
}

// Its owner does not want the result.  A task that has not started never does,
// and one that has is waited for
BASICALLY_EXPORT void basically_task_drop( void *handle ) {
	auto *t = static_cast<task *>( handle );
	if( claim( t ) ) {
		call( t, operation::abandon );
	} else {
		wait_until_done( t );
		call( t, operation::discard );
	}
	release( t );
}

// Lets it run on its own.  Whoever is last, this or the thread that runs it,
// destroys the result
BASICALLY_EXPORT void basically_task_detach( void *handle ) {
	auto *t = static_cast<task *>( handle );
	auto const before = t->state.fetch_or( detached, std::memory_order_acq_rel );
	if( ( before & phase_mask ) == done ) {
		call( t, operation::discard );
	} else if( not the_pool( ).has_threads( ) and claim( t ) ) {
		run( t );
	}
	release( t );
}
