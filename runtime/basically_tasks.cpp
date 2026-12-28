// Tasks: a pool of threads that runs the callables given to std.task.run.
//
// A task is one block of memory.  This file owns its header, and the compiler
// what follows: the callable, and the result or error it gives.  entry, which
// the compiler writes, does what needs their types.
//
// Two things refer to a task, so it is freed when both are done with it: the
// queue, until a thread takes it out, and the Task object that owns it.  A task
// that is not started has only its owner.
//
// A token is the only thing that threads share.  Each has a parent, whose
// cancellation cancels it too, and a time after which it is cancelled.

#include "basically_tasks.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <mutex>
#include <new>
#include <system_error>
#include <thread>
#include <vector>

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
	// Something waits for it on its meeting_place, not on the state
	constexpr std::uint32_t watched = 8;
	// Something waits for it and others, at the meeting place of groups
	constexpr std::uint32_t grouped = 16;

	// Times are nanoseconds of the steady clock
	constexpr auto never = std::numeric_limits<std::int64_t>::max( );

	std::int64_t now( ) {
		return std::chrono::duration_cast<std::chrono::nanoseconds>(
		         std::chrono::steady_clock::now( ).time_since_epoch( ) )
		  .count( );
	}

	std::int64_t time_after( std::int64_t duration ) {
		auto const start = now( );
		return duration > never - start ? never : start + std::max<std::int64_t>( duration, 0 );
	}

	// Where threads wait for something that is not one atomic, until a time
	struct meeting_place {
		std::mutex mutex{ };
		std::condition_variable changed{ };

		template<typename Predicate>
		bool wait_until( std::int64_t time, Predicate ready ) {
			auto lock = std::unique_lock( mutex );
			if( time == never ) {
				changed.wait( lock, ready );
				return true;
			}
			return changed.wait_until(
			  lock, std::chrono::steady_clock::time_point( std::chrono::nanoseconds( time ) ), ready );
		}

		// What ready looks at has changed.  Taking the mutex makes sure that no
		// thread is between looking and waiting
		void notify( ) {
			{ auto const lock = std::lock_guard( mutex ); }
			changed.notify_all( );
		}
	};

	// Never destroyed, as threads can still use them while the program exits
	meeting_place &place_of( void const *t ) {
		static auto *const places = new std::array<meeting_place, 16>( );
		return ( *places )[( reinterpret_cast<std::uintptr_t>( t ) / 64U ) % places->size( )];
	}

	// Where threads wait for one of several tasks
	meeting_place &groups( ) {
		static auto *const result = new meeting_place( );
		return *result;
	}

	// Where threads sleep that a token can wake
	meeting_place &sleepers( ) {
		static auto *const result = new meeting_place( );
		return *result;
	}

	struct token {
		token *const parent;
		std::atomic<std::int64_t> cancelled_at{ never };
		std::atomic<std::uint32_t> references{ 1 };
		// The tokens of the tasks that its task uses the results of, which are not
		// wanted either when it is cancelled.  Does not change once there is a
		// second reference to the token
		std::vector<token *> sources{ };
	};

	void retain( token *t ) {
		if( t ) {
			t->references.fetch_add( 1, std::memory_order_relaxed );
		}
	}

	void release( token *t ) {
		// Without recursion, as both chains can be long
		auto pending = std::vector<token *>( );
		while( t ) {
			auto *next = static_cast<token *>( nullptr );
			if( t->references.fetch_sub( 1, std::memory_order_acq_rel ) == 1 ) {
				next = t->parent;
				pending.insert( pending.end( ), t->sources.begin( ), t->sources.end( ) );
				delete t;
			}
			if( not next and not pending.empty( ) ) {
				next = pending.back( );
				pending.pop_back( );
			}
			t = next;
		}
	}

	// When it, or one it comes from, is or was cancelled
	std::int64_t cancel_time( token const *t ) {
		auto result = never;
		for( ; t; t = t->parent ) {
			result = std::min( result, t->cancelled_at.load( std::memory_order_acquire ) );
		}
		return result;
	}

	bool is_cancelled( token const *t ) {
		auto const time = cancel_time( t );
		// The clock is only read when there is a time to compare it to
		return time != never and ( time == 0 or time <= now( ) );
	}

	void cancel_at( token *t, std::int64_t time ) {
		auto pending = std::vector<token *>{ t };
		while( not pending.empty( ) ) {
			auto *const next = pending.back( );
			pending.pop_back( );
			auto known = next->cancelled_at.load( std::memory_order_relaxed );
			while( time < known and
			       not next->cancelled_at.compare_exchange_weak( known, time, std::memory_order_acq_rel,
			                                                     std::memory_order_relaxed ) ) {}
			pending.insert( pending.end( ), next->sources.begin( ), next->sources.end( ) );
		}
		sleepers( ).notify( );
	}

	struct task {
		entry_function entry;
		std::size_t align;
		std::atomic<std::uint32_t> state{ queued };
		std::atomic<std::uint32_t> references{ 1 };
		// Set before it starts
		token *cancellation = nullptr;
		// Only its owner uses it
		bool in_pool = false;
		// Written before it is done, and read after
		std::int64_t finished = never;
		// The task to start when this one is done, which it has a reference to.
		// Or finished_marker, when it is done
		std::atomic<task *> next{ nullptr };
	};

	task *finished_marker( ) {
		static auto marker = task{ nullptr, 0 };
		return &marker;
	}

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
		while( t and t->references.fetch_sub( 1, std::memory_order_acq_rel ) == 1 ) {
			auto const align = std::align_val_t{ t->align };
			release( t->cancellation );
			// One that never ran did not start the next
			auto *next = t->next.load( std::memory_order_acquire );
			if( next == finished_marker( ) ) {
				next = nullptr;
			}
			t->~task( );
			::operator delete( static_cast<void *>( t ), align );
			t = next;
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

	void add_to_pool( task *t );

	// The caller claimed it, and has a reference to it
	void run( task *t ) {
		call( t, operation::run );
		t->finished = now( );
		auto const before = t->state.fetch_add( done - started, std::memory_order_acq_rel );
		if( ( before & detached ) != 0 ) {
			call( t, operation::discard );
		} else {
			t->state.notify_all( );
			if( ( before & watched ) != 0 ) {
				place_of( t ).notify( );
			}
			if( ( before & grouped ) != 0 ) {
				groups( ).notify( );
			}
		}
		if( auto *const next = t->next.exchange( finished_marker( ), std::memory_order_acq_rel ); next ) {
			add_to_pool( next );
		}
	}

	bool is_done( task const *t ) {
		return ( t->state.load( std::memory_order_acquire ) & phase_mask ) == done;
	}

	// Of a task that is done.  Its block starts with the tag of its error, which
	// is 0 for none
	bool has_failed( task *t ) {
		return *static_cast<std::int64_t const *>( block_of( t ) ) != 0;
	}

	void wait_until_done( task *t ) {
		auto state = t->state.load( std::memory_order_acquire );
		while( ( state & phase_mask ) != done ) {
			t->state.wait( state, std::memory_order_acquire );
			state = t->state.load( std::memory_order_acquire );
		}
	}

	// Whether this thread is one of the pool's
	thread_local bool in_pool_thread = false;

	class pool {
		std::mutex m_mutex{ };
		std::condition_variable m_added{ };
		std::deque<task *> m_queue{ };
		std::size_t m_threads = 0;
		std::size_t m_idle = 0;
		// Threads of the pool that wait until a time, so others can take their place
		std::size_t m_blocked = 0;
		std::size_t const m_limit = std::max<std::size_t>( 1, std::thread::hardware_concurrency( ) );

		// With the mutex locked
		void add_thread_if_needed( ) {
			if( m_queue.size( ) <= m_idle or m_threads >= m_limit + m_blocked ) {
				return;
			}
			try {
				std::thread( [this] { work( ); } ).detach( );
				++m_threads;
			} catch( std::system_error const & ) {
				// The ones there are do the work
			}
		}

		void work( ) {
			in_pool_thread = true;
			auto lock = std::unique_lock( m_mutex );
			while( true ) {
				while( m_queue.empty( ) ) {
					if( m_threads > m_limit + m_blocked ) {
						// It took the place of one that waited, which is back
						--m_threads;
						return;
					}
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
			add_thread_if_needed( );
			m_added.notify_one( );
		}

		// Around waiting until a time.  A task that is waited for that way can be
		// one that has not started, and needs a thread even when every thread of
		// the pool waits
		void begin_blocked( ) {
			if( in_pool_thread ) {
				auto const lock = std::lock_guard( m_mutex );
				++m_blocked;
				add_thread_if_needed( );
			}
		}

		void end_blocked( ) {
			if( in_pool_thread ) {
				auto const lock = std::lock_guard( m_mutex );
				--m_blocked;
			}
		}

		[[nodiscard]] std::size_t limit( ) const {
			return m_limit;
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

	// With a reference to it, which the pool then has.  A thread that waited for
	// it can have run it already
	void add_to_pool( task *t ) {
		if( ( t->state.load( std::memory_order_acquire ) & phase_mask ) == queued ) {
			the_pool( ).add( t );
		} else {
			release( t );
		}
	}

	// Gives it to the pool, unless it was already, or something will
	void start( task *t ) {
		if( not t->in_pool ) {
			t->in_pool = true;
			t->references.fetch_add( 1, std::memory_order_relaxed );
			the_pool( ).add( t );
		}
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
	start( static_cast<task *>( handle ) );
}

// Starts it when first is done, whose result it uses
BASICALLY_EXPORT void basically_task_start_after( void *handle, void *first ) {
	auto *const t = static_cast<task *>( handle );
	auto *const before = static_cast<task *>( first );
	t->in_pool = true;
	t->references.fetch_add( 1, std::memory_order_relaxed );
	if( not is_done( before ) ) {
		start( before );
	}
	auto *expected = static_cast<task *>( nullptr );
	if( not before->next.compare_exchange_strong( expected, t, std::memory_order_acq_rel,
	                                              std::memory_order_acquire ) ) {
		// It is done
		add_to_pool( t );
	}
}

// The token that dropping the task cancels.  The task keeps a reference to it
BASICALLY_EXPORT void basically_task_set_token( void *handle, void *cancellation ) {
	auto *const c = static_cast<token *>( cancellation );
	retain( c );
	static_cast<task *>( handle )->cancellation = c;
}

// A new reference to the task's token
BASICALLY_EXPORT void *basically_task_token( void *handle ) {
	auto *const c = static_cast<task *>( handle )->cancellation;
	retain( c );
	return c;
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

// Waits for the task until a time, and gives whether it was done by then.  It
// does not run the task itself, as that could take longer
BASICALLY_EXPORT bool basically_task_wait_until( void *handle, std::int64_t time ) {
	auto *t = static_cast<task *>( handle );
	if( not is_done( t ) ) {
		start( t );
		if( not the_pool( ).has_threads( ) ) {
			// Nothing else can
			basically_task_wait( t );
		} else if( time > now( ) and
		           ( t->state.fetch_or( watched, std::memory_order_acq_rel ) & phase_mask ) != done ) {
			the_pool( ).begin_blocked( );
			(void)place_of( t ).wait_until( time, [t] { return is_done( t ); } );
			the_pool( ).end_blocked( );
		}
	}
	return is_done( t ) and t->finished <= time;
}

// Waits until each of the tasks is done, or one is that ends the wait: any, or
// with until_error one that failed.  Gives the index of that one, the first of
// them to be done, or -1.  It does not run them itself, as a task that ends the
// wait could then not
BASICALLY_EXPORT std::int64_t basically_tasks_wait( void *const *handles, std::int64_t count, bool until_error ) {
	auto const task_at = [&]( std::int64_t n ) { return static_cast<task *>( handles[n] ); };
	auto const first_to_end = [&] {
		auto result = std::int64_t{ -1 };
		for( std::int64_t n = 0; n < count; ++n ) {
			auto *const t = task_at( n );
			if( is_done( t ) and ( not until_error or has_failed( t ) ) and
			    ( result < 0 or t->finished < task_at( result )->finished ) ) {
				result = n;
			}
		}
		return result;
	};
	auto const all_done = [&] {
		for( std::int64_t n = 0; n < count; ++n ) {
			if( not is_done( task_at( n ) ) ) {
				return false;
			}
		}
		return true;
	};
	auto const ended = [&] { return first_to_end( ) >= 0 or all_done( ); };
	for( std::int64_t n = 0; n < count; ++n ) {
		if( not is_done( task_at( n ) ) ) {
			start( task_at( n ) );
			task_at( n )->state.fetch_or( grouped, std::memory_order_acq_rel );
		}
	}
	if( not the_pool( ).has_threads( ) ) {
		// Nothing else can run them
		for( std::int64_t n = 0; n < count and not ended( ); ++n ) {
			basically_task_wait( handles[n] );
		}
	}
	if( not ended( ) ) {
		the_pool( ).begin_blocked( );
		(void)groups( ).wait_until( never, ended );
		the_pool( ).end_blocked( );
	}
	return first_to_end( );
}

// Its owner has taken the result or error
BASICALLY_EXPORT void basically_task_free( void *handle ) {
	release( static_cast<task *>( handle ) );
}

// Its owner does not want the result.  A task that has not started never does,
// and one that has is cancelled and waited for
BASICALLY_EXPORT void basically_task_drop( void *handle ) {
	auto *t = static_cast<task *>( handle );
	if( claim( t ) ) {
		call( t, operation::abandon );
	} else {
		if( t->cancellation ) {
			cancel_at( t->cancellation, 0 );
		}
		wait_until_done( t );
		call( t, operation::discard );
	}
	release( t );
}

// Lets it run on its own.  Whoever is last, this or the thread that runs it,
// destroys the result
BASICALLY_EXPORT void basically_task_detach( void *handle ) {
	auto *t = static_cast<task *>( handle );
	if( not is_done( t ) ) {
		start( t );
	}
	auto const before = t->state.fetch_or( detached, std::memory_order_acq_rel );
	if( ( before & phase_mask ) == done ) {
		call( t, operation::discard );
	} else if( not the_pool( ).has_threads( ) and claim( t ) ) {
		run( t );
	}
	release( t );
}

// A token that is cancelled when parent is, which can be null
BASICALLY_EXPORT void *basically_token_new( void *parent ) {
	auto *const p = static_cast<token *>( parent );
	retain( p );
	return new token{ p };
}

// The token of a task that uses the results of others: cancelling it cancels
// theirs.  When theirs all have the same parent, so has it
BASICALLY_EXPORT void *basically_token_of_tasks( void *const *handles, std::int64_t count ) {
	auto const token_at = [&]( std::int64_t n ) { return static_cast<task *>( handles[n] )->cancellation; };
	auto *parent = count > 0 ? token_at( 0 )->parent : nullptr;
	for( std::int64_t n = 1; n < count; ++n ) {
		if( token_at( n )->parent != parent ) {
			parent = nullptr;
		}
	}
	retain( parent );
	auto *const result = new token{ parent };
	for( std::int64_t n = 0; n < count; ++n ) {
		retain( token_at( n ) );
		result->sources.push_back( token_at( n ) );
	}
	return result;
}

BASICALLY_EXPORT void basically_token_retain( void *handle ) {
	retain( static_cast<token *>( handle ) );
}

BASICALLY_EXPORT void basically_token_release( void *handle ) {
	release( static_cast<token *>( handle ) );
}

// Cancels it at a time, or now when that has passed.  The earliest time counts
BASICALLY_EXPORT void basically_token_cancel_at( void *handle, std::int64_t time ) {
	if( handle ) {
		cancel_at( static_cast<token *>( handle ), time );
	}
}

BASICALLY_EXPORT bool basically_token_is_cancelled( void *handle ) {
	return is_cancelled( static_cast<token *>( handle ) );
}

void basically_runtime::wait_for_event( void *handle, std::int64_t time, bool ( *ready )( void * ), void *context ) {
	auto *const c = static_cast<token *>( handle );
	auto const is_over = [&] { return is_cancelled( c ) or ( ready and ready( context ) ); };
	if( is_over( ) or ( time != never and now( ) >= time ) ) {
		return;
	}
	the_pool( ).begin_blocked( );
	while( not is_over( ) and now( ) < time ) {
		auto const until = std::min( time, cancel_time( c ) );
		(void)sleepers( ).wait_until( until, [&] { return is_over( ) or cancel_time( c ) < until; } );
	}
	the_pool( ).end_blocked( );
}

void basically_runtime::wake_waiters( ) {
	sleepers( ).notify( );
}

// Sleeps, unless the token is cancelled, which wakes it.  A null token never is
BASICALLY_EXPORT void basically_token_sleep( void *handle, std::int64_t duration ) {
	basically_runtime::wait_for_event( handle, time_after( duration ), nullptr, nullptr );
}

BASICALLY_EXPORT std::int64_t basically_time_after( std::int64_t duration ) {
	return time_after( duration );
}

// How many tasks can run at once
BASICALLY_EXPORT std::int64_t basically_task_threads( ) {
	return static_cast<std::int64_t>( the_pool( ).limit( ) );
}
