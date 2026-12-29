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
//
// Every wait for a task or a channel goes through wait_in, with one mutex, so
// that whether all the threads of a program are stuck can be asked exactly.
//
// A channel is a ring of slots, which it moves bytes in and out of.  What they
// are, and what has to be done with one that is not received, the library knows.

#include "basically_tasks.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <limits>
#include <mutex>
#include <new>
#include <system_error>
#include <thread>
#include <utility>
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
	// Something waits for it, alone or with others
	constexpr std::uint32_t watched = 8;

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

	// Where threads sleep that a token can wake
	meeting_place &sleepers( ) {
		static auto *const result = new meeting_place( );
		return *result;
	}

	struct token {
		token *const parent;
		std::atomic<std::int64_t> cancelled_at{ never };
		std::atomic<std::uint32_t> references{ 1 };
		// Something other than a thread of the program's can cancel it, as a
		// signal can
		std::atomic<bool> external{ false };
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

	bool is_external( token const *t ) {
		for( ; t; t = t->parent ) {
			if( t->external.load( std::memory_order_acquire ) ) {
				return true;
			}
		}
		return false;
	}

	// The token of the task that the thread runs, or null
	thread_local token *current_token = nullptr;

	// Whether the thread is Main's or one of the pool's, whose waits can show
	// that the program is stuck
	thread_local bool counted_thread = false;

	// Only a program can be sure that it knows all the threads that could wake
	// its own, so only its Main turns this on, and a library never does
	std::atomic<bool> detects_deadlocks{ false };

	// The task that the thread runs, or 0, and whether the thread is Main's
	thread_local std::uint64_t current_task = 0;
	thread_local bool main_thread = false;

	// Tasks and channels are numbered as they are made, for what a deadlock says
	std::atomic<std::uint64_t> tasks_made{ 0 };
	std::atomic<std::uint64_t> channels_made{ 0 };

	// What a wait is for, which says what its subject is
	enum class wait_kind { other, task, tasks, send, receive };

	// A thread that waits
	struct waiter {
		std::condition_variable wake{ };
		// What it waits for, or null when that is several things
		void const *subject;
		std::array<token const *, 2> tokens;
		bool ( *ready )( void const * );
		void const *context;
		bool counted;
		bool has_time_limit;
		wait_kind kind;
		std::uint64_t task_number;
		bool is_main;
		// Woken for a value or a slot of a channel, and has not yet looked
		bool chosen = false;
	};

	struct scheduler {
		std::mutex mutex{ };
		std::vector<waiter *> waiting{ };
	};

	// Never destroyed, as threads can still use it while the program exits
	scheduler &the_scheduler( ) {
		static auto *const result = new scheduler( );
		return *result;
	}

	// With the scheduler's mutex locked, wakes what waits for subject, which looks
	// again
	void wake_locked( void const *subject ) {
		for( auto *w : the_scheduler( ).waiting ) {
			if( w->subject == subject or not w->subject ) {
				w->wake.notify_one( );
			}
		}
	}

	// With the scheduler's mutex locked, wakes one that waits to send or receive
	// on a channel, as there is room or a value for one.  When it leaves without
	// taking that, it wakes the next
	void wake_one_locked( void const *subject, wait_kind kind ) {
		for( auto *w : the_scheduler( ).waiting ) {
			if( w->subject == subject and w->kind == kind and not w->chosen ) {
				w->chosen = true;
				w->wake.notify_one( );
				return;
			}
		}
	}

	void wake( void const *subject ) {
		auto const lock = std::lock_guard( the_scheduler( ).mutex );
		wake_locked( subject );
	}

	// A token was cancelled, or has a new time to be
	void wake_all( ) {
		auto &s = the_scheduler( );
		auto const lock = std::lock_guard( s.mutex );
		for( auto *w : s.waiting ) {
			w->wake.notify_one( );
		}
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
		wake_all( );
	}

	// Nothing but another thread of the program can end its wait
	bool is_stuck( waiter const &w ) {
		if( w.has_time_limit ) {
			return false;
		}
		for( auto const *t : w.tokens ) {
			if( cancel_time( t ) != never or is_external( t ) ) {
				return false;
			}
		}
		// It can have been woken, and not have run yet
		return not w.ready( w.context );
	}

	struct task {
		entry_function entry;
		std::size_t align;
		std::atomic<std::uint32_t> state{ queued };
		std::atomic<std::uint32_t> references{ 1 };
		// Set before it starts
		std::uint64_t number = 0;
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
		// Waits for channels watch the token of the task they are in, which can be
		// inside another when a thread runs what it waits for
		auto *const outer = std::exchange( current_token, t->cancellation );
		auto const outer_task = std::exchange( current_task, t->number );
		call( t, operation::run );
		current_token = outer;
		current_task = outer_task;
		t->finished = now( );
		auto const before = t->state.fetch_add( done - started, std::memory_order_acq_rel );
		if( ( before & detached ) != 0 ) {
			call( t, operation::discard );
		} else if( ( before & watched ) != 0 ) {
			wake( t );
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

	// Whether this thread is one of the pool's
	thread_local bool in_pool_thread = false;

	void check_for_deadlock( );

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
			counted_thread = true;
			auto lock = std::unique_lock( m_mutex );
			while( true ) {
				while( m_queue.empty( ) ) {
					if( m_threads > m_limit + m_blocked ) {
						// It took the place of one that waited, which is back
						--m_threads;
						lock.unlock( );
						check_for_deadlock( );
						return;
					}
					++m_idle;
					// It no longer counts as busy, so the others can be all stuck
					lock.unlock( );
					check_for_deadlock( );
					lock.lock( );
					if( m_queue.empty( ) ) {
						m_added.wait( lock );
					}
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

		// Around waiting.  A task that has not started can be what ends the wait,
		// and needs a thread even when every thread of the pool waits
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

		// How many threads run tasks, or -1 when there are tasks left to run
		std::int64_t busy_threads( ) {
			auto const lock = std::lock_guard( m_mutex );
			if( not m_queue.empty( ) ) {
				return -1;
			}
			return static_cast<std::int64_t>( m_threads - m_idle );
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

	// With the scheduler's mutex locked, says who waits for what
	void report_deadlock( );

	// With the scheduler's mutex locked.  Main and every busy thread of the pool
	// being stuck is a deadlock, as nothing is left that could wake one
	void check_locked( ) {
		if( not detects_deadlocks.load( std::memory_order_relaxed ) ) {
			return;
		}
		auto const &waiting = the_scheduler( ).waiting;
		auto const stuck = std::count_if( waiting.begin( ), waiting.end( ), []( waiter const *w ) {
			return w->counted and is_stuck( *w );
		} );
		if( stuck == 0 ) {
			return;
		}
		auto const busy = the_pool( ).busy_threads( );
		if( busy >= 0 and stuck == busy + 1 ) {
			report_deadlock( );
			std::abort( );
		}
	}

	void check_for_deadlock( ) {
		if( detects_deadlocks.load( std::memory_order_relaxed ) ) {
			auto const lock = std::lock_guard( the_scheduler( ).mutex );
			check_locked( );
		}
	}

	enum class wait_result { ready, cancelled, timed_out };

	// Waits, with the scheduler's mutex locked, until ready gives true, one of the
	// tokens is cancelled, or the time.  A null token never is.  ready is also
	// asked by other threads, with the mutex locked
	template<typename Ready>
	wait_result wait_in( std::unique_lock<std::mutex> &lock, void const *subject, std::int64_t time,
	                     std::array<token const *, 2> tokens, Ready const &ready,
	                     wait_kind kind = wait_kind::other ) {
		auto const outcome = [&]( ) -> std::pair<bool, wait_result> {
			if( is_cancelled( tokens[0] ) or is_cancelled( tokens[1] ) ) {
				return { true, wait_result::cancelled };
			}
			if( ready( ) ) {
				return { true, wait_result::ready };
			}
			if( time != never and now( ) >= time ) {
				return { true, wait_result::timed_out };
			}
			return { false, wait_result::ready };
		};
		if( auto const [over, result] = outcome( ); over ) {
			return result;
		}
		auto self = waiter{ .subject = subject,
		                    .tokens = tokens,
		                    .ready =
		                      []( void const *r ) {
			                      return static_cast<bool>( ( *static_cast<Ready const *>( r ) )( ) );
		                      },
		                    .context = &ready,
		                    .counted = counted_thread,
		                    .has_time_limit = time != never,
		                    .kind = kind,
		                    .task_number = current_task,
		                    .is_main = main_thread };
		auto &waiting = the_scheduler( ).waiting;
		waiting.push_back( &self );
		the_pool( ).begin_blocked( );
		check_locked( );
		auto found = outcome( );
		while( not found.first ) {
			auto const until = std::min( { time, cancel_time( tokens[0] ), cancel_time( tokens[1] ) } );
			// Anything it was woken for is gone
			self.chosen = false;
			if( until == never ) {
				self.wake.wait( lock );
			} else {
				(void)self.wake.wait_until(
				  lock, std::chrono::steady_clock::time_point( std::chrono::nanoseconds( until ) ) );
			}
			found = outcome( );
		}
		the_pool( ).end_blocked( );
		std::erase( waiting, &self );
		if( self.chosen and found.second != wait_result::ready ) {
			wake_one_locked( subject, kind );
		}
		return found.second;
	}

	// What a channel operation gives.  The library uses the same numbers
	enum class channel_result : std::int64_t { done = 0, closed = 1, cancelled = 2, timed_out = 3 };

	channel_result after_wait( wait_result r ) {
		switch( r ) {
		case wait_result::ready:
			return channel_result::done;
		case wait_result::cancelled:
			return channel_result::cancelled;
		case wait_result::timed_out:
			return channel_result::timed_out;
		}
		std::abort( );
	}

	// Everything but the sizes is used with the scheduler's mutex locked
	struct channel {
		std::size_t const capacity;
		std::size_t const size;
		std::size_t const align;
		std::byte *const slots;
		// Where the oldest value is, and how many there are
		std::size_t first = 0;
		std::size_t count = 0;
		std::size_t senders = 1;
		std::size_t receivers = 1;
		// The ends, and the last Receiver while it destroys what is left.  The
		// channel is freed when there are none
		std::size_t references = 2;
		std::uint64_t number = 0;

		[[nodiscard]] std::byte *slot( std::size_t n ) const {
			return slots + ( first + n ) % capacity * size;
		}

		void take( void *out ) {
			std::memcpy( out, slot( 0 ), size );
			first = ( first + 1 ) % capacity;
			--count;
		}
	};

	// With the scheduler's mutex locked.  Gives whether that was the last
	bool drop_reference( channel *c ) {
		return --c->references == 0;
	}

	void destroy( channel *c ) {
		::operator delete( static_cast<void *>( c->slots ), std::align_val_t{ c->align } );
		delete c;
	}

	void report_deadlock( ) {
		// Enough to find the cause, when thousands of tasks are stuck
		constexpr std::size_t most_shown = 20;
		auto stuck = std::vector<waiter const *>( );
		for( auto const *w : the_scheduler( ).waiting ) {
			if( w->counted and is_stuck( *w ) ) {
				stuck.push_back( w );
			}
		}
		// Main first, then in the order the tasks were made
		std::sort( stuck.begin( ), stuck.end( ), []( waiter const *a, waiter const *b ) {
			return a->task_number < b->task_number;
		} );
		auto const number = []( std::uint64_t n ) { return static_cast<unsigned long long>( n ); };
		auto channels = std::vector<channel const *>( );
		(void)std::fputs( "Fatal error: task/channel deadlock detected\n", stderr );
		for( std::size_t n = 0; n < stuck.size( ) and n < most_shown; ++n ) {
			auto const &w = *stuck[n];
			if( w.task_number == 0 ) {
				(void)std::fputs( "Main", stderr );
			} else {
				(void)std::fprintf( stderr, "Task #%llu%s", number( w.task_number ), w.is_main ? ", run by Main" : "" );
			}
			switch( w.kind ) {
			case wait_kind::task:
				(void)std::fprintf( stderr, ": waiting for task #%llu\n",
				                    number( static_cast<task const *>( w.subject )->number ) );
				break;
			case wait_kind::tasks:
				(void)std::fputs( ": waiting for one of several tasks\n", stderr );
				break;
			case wait_kind::send:
			case wait_kind::receive: {
				auto const *const c = static_cast<channel const *>( w.subject );
				(void)std::fprintf( stderr, ": waiting to %s channel #%llu\n",
				                    w.kind == wait_kind::send ? "send on" : "receive on", number( c->number ) );
				if( std::find( channels.begin( ), channels.end( ), c ) == channels.end( ) ) {
					channels.push_back( c );
				}
				break;
			}
			case wait_kind::other:
				(void)std::fputs( ": waiting\n", stderr );
				break;
			}
		}
		if( stuck.size( ) > most_shown ) {
			(void)std::fprintf( stderr, "and %llu more\n", number( stuck.size( ) - most_shown ) );
		}
		for( auto const *c : channels ) {
			(void)std::fprintf( stderr, "Channel #%llu: %llu/%llu queued; %llu sender%s, %llu receiver%s\n",
			                    number( c->number ), number( c->count ), number( c->capacity ), number( c->senders ),
			                    c->senders == 1 ? "" : "s", number( c->receivers ), c->receivers == 1 ? "" : "s" );
		}
		(void)std::fputs( "No runnable tasks or independent wake sources remain.\n", stderr );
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

	// Waits for a task that a thread runs, or will.  Gives whether it was done by
	// the time.  Task waits do not watch the token of the task they are in
	bool wait_until_done( task *t, std::int64_t time = never ) {
		if( is_done( t ) ) {
			return true;
		}
		auto lock = std::unique_lock( the_scheduler( ).mutex );
		t->state.fetch_or( watched, std::memory_order_acq_rel );
		return wait_in( lock, t, time, { }, [t] { return is_done( t ); }, wait_kind::task ) == wait_result::ready;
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
	auto *const result = ::new( memory ) task{ entry, alignment };
	result->number = tasks_made.fetch_add( 1, std::memory_order_relaxed ) + 1;
	return result;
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
		(void)wait_until_done( t );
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
		} else {
			(void)wait_until_done( t, time );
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
			task_at( n )->state.fetch_or( watched, std::memory_order_acq_rel );
		}
	}
	if( not the_pool( ).has_threads( ) ) {
		// Nothing else can run them
		for( std::int64_t n = 0; n < count and not ended( ); ++n ) {
			basically_task_wait( handles[n] );
		}
	}
	if( not ended( ) ) {
		auto lock = std::unique_lock( the_scheduler( ).mutex );
		(void)wait_in( lock, nullptr, never, { }, ended, wait_kind::tasks );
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
		(void)wait_until_done( t );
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

// Turns on the check for deadlocks, for the thread that calls it.  Main does,
// when the program uses tasks
BASICALLY_EXPORT void basically_deadlocks_detect( ) {
	counted_thread = true;
	main_thread = true;
	detects_deadlocks.store( true, std::memory_order_relaxed );
}

void basically_runtime::cancelled_externally( void *handle ) {
	static_cast<token *>( handle )->external.store( true, std::memory_order_release );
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

// A channel of capacity values of size bytes, with one Sender and one Receiver.
// Null when the slots would be larger than memory can be
BASICALLY_EXPORT void *basically_channel_new( std::int64_t capacity, std::int64_t size, std::int64_t align ) {
	if( capacity < 1 or size < 1 or align < 1 or capacity > std::numeric_limits<std::ptrdiff_t>::max( ) / size ) {
		return nullptr;
	}
	auto const count = static_cast<std::size_t>( capacity );
	auto const bytes = static_cast<std::size_t>( size );
	auto const alignment = static_cast<std::size_t>( align );
	auto *const slots = static_cast<std::byte *>( ::operator new( count * bytes, std::align_val_t{ alignment } ) );
	auto *const result = new channel{ count, bytes, alignment, slots };
	result->number = channels_made.fetch_add( 1, std::memory_order_relaxed ) + 1;
	return result;
}

// Waits for room, then copies the value at item in.  When it gives anything but
// done, the value is still the caller's
BASICALLY_EXPORT std::int64_t basically_channel_send( void *handle, void const *item, void *cancellation,
                                                      std::int64_t time ) {
	auto *const c = static_cast<channel *>( handle );
	auto lock = std::unique_lock( the_scheduler( ).mutex );
	auto const waited =
	  wait_in( lock, c, time, { current_token, static_cast<token *>( cancellation ) },
	           [c] { return c->receivers == 0 or c->count < c->capacity; }, wait_kind::send );
	auto result = after_wait( waited );
	if( result == channel_result::done ) {
		if( c->receivers == 0 ) {
			result = channel_result::closed;
		} else {
			std::memcpy( c->slot( c->count ), item, c->size );
			++c->count;
			wake_one_locked( c, wait_kind::receive );
		}
	}
	return static_cast<std::int64_t>( result );
}

// Waits for a value, then moves it to out.  closed when there is none and can be
// no more
BASICALLY_EXPORT std::int64_t basically_channel_receive( void *handle, void *out, void *cancellation,
                                                         std::int64_t time ) {
	auto *const c = static_cast<channel *>( handle );
	auto lock = std::unique_lock( the_scheduler( ).mutex );
	auto const waited = wait_in( lock, c, time, { current_token, static_cast<token *>( cancellation ) },
	                             [c] { return c->count > 0 or c->senders == 0; }, wait_kind::receive );
	auto result = after_wait( waited );
	if( result == channel_result::done ) {
		if( c->count == 0 ) {
			result = channel_result::closed;
		} else {
			c->take( out );
			wake_one_locked( c, wait_kind::send );
		}
	}
	return static_cast<std::int64_t>( result );
}

// Whether no Receiver is left
BASICALLY_EXPORT bool basically_channel_sender_is_closed( void *handle ) {
	auto *const c = static_cast<channel *>( handle );
	auto const lock = std::lock_guard( the_scheduler( ).mutex );
	return c->receivers == 0;
}

// Whether no Sender is left, and nothing is left to receive
BASICALLY_EXPORT bool basically_channel_receiver_is_closed( void *handle ) {
	auto *const c = static_cast<channel *>( handle );
	auto const lock = std::lock_guard( the_scheduler( ).mutex );
	return c->senders == 0 and c->count == 0;
}

// A copy of a Sender
BASICALLY_EXPORT void basically_channel_retain_sender( void *handle ) {
	auto *const c = static_cast<channel *>( handle );
	auto const lock = std::lock_guard( the_scheduler( ).mutex );
	++c->senders;
	++c->references;
}

// A copy of a Receiver
BASICALLY_EXPORT void basically_channel_retain_receiver( void *handle ) {
	auto *const c = static_cast<channel *>( handle );
	auto const lock = std::lock_guard( the_scheduler( ).mutex );
	++c->receivers;
	++c->references;
}

// A Sender is closed or destroyed
BASICALLY_EXPORT void basically_channel_release_sender( void *handle ) {
	auto *const c = static_cast<channel *>( handle );
	auto lock = std::unique_lock( the_scheduler( ).mutex );
	if( --c->senders == 0 ) {
		wake_locked( c );
	}
	auto const is_last = drop_reference( c );
	lock.unlock( );
	if( is_last ) {
		destroy( c );
	}
}

// A Receiver is closed or destroyed.  True when it was the last: the caller then
// takes what is left with basically_channel_discard, to destroy it, and calls
// basically_channel_free
BASICALLY_EXPORT bool basically_channel_release_receiver( void *handle ) {
	auto *const c = static_cast<channel *>( handle );
	auto lock = std::unique_lock( the_scheduler( ).mutex );
	if( --c->receivers == 0 ) {
		wake_locked( c );
		return true;
	}
	// Another Receiver has a reference, so this cannot be the last
	(void)drop_reference( c );
	return false;
}

// Moves a value that no Receiver is left for to out, or gives false
BASICALLY_EXPORT bool basically_channel_discard( void *handle, void *out ) {
	auto *const c = static_cast<channel *>( handle );
	auto const lock = std::lock_guard( the_scheduler( ).mutex );
	if( c->count == 0 ) {
		return false;
	}
	c->take( out );
	return true;
}

// Ends what the last Receiver does
BASICALLY_EXPORT void basically_channel_free( void *handle ) {
	auto *const c = static_cast<channel *>( handle );
	auto lock = std::unique_lock( the_scheduler( ).mutex );
	auto const is_last = drop_reference( c );
	lock.unlock( );
	if( is_last ) {
		destroy( c );
	}
}
