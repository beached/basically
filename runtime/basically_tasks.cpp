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
	inline void cpu_relax( ) {
#if defined( __x86_64__ ) or defined( __i386__ )
		__builtin_ia32_pause( );
#elif defined( __aarch64__ )
		asm volatile( "yield" ::: "memory" );
#endif
	}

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
		// Used for task/generic waits; channel waits use the channel's own CVs
		std::condition_variable *wake = nullptr;
		// What it waits for, or null when that is several things
		void const *subject = nullptr;
		std::array<token const *, 2> tokens{ };
		bool ( *ready )( void const * ) = nullptr;
		void const *context = nullptr;
		bool counted = false;
		bool has_time_limit = false;
		wait_kind kind = wait_kind::other;
		std::uint64_t task_number = 0;
		bool is_main = false;
		// Cleared before a waking channel waiter mutates queue state, so deadlock
		// detection cannot mistake it for still stuck
		std::atomic<bool> active{ true };
		// Intrusive links in scheduler::waiting
		waiter *prev = nullptr;
		waiter *next = nullptr;
	};

	struct scheduler {
		std::mutex mutex{ };
		waiter *waiting_head = nullptr;
		waiter *waiting_tail = nullptr;
		std::size_t waiting_count = 0;
		std::size_t counted_waiting = 0;
	};

	// Never destroyed, as threads can still use it while the program exits
	scheduler &the_scheduler( ) {
		static auto *const result = new scheduler( );
		return *result;
	}

	void link_waiter_locked( waiter &w ) {
		auto &s = the_scheduler( );
		w.prev = s.waiting_tail;
		w.next = nullptr;
		if( s.waiting_tail ) {
			s.waiting_tail->next = &w;
		} else {
			s.waiting_head = &w;
		}
		s.waiting_tail = &w;
		++s.waiting_count;
		if( w.counted ) {
			++s.counted_waiting;
		}
	}

	void unlink_waiter_locked( waiter &w ) {
		auto &s = the_scheduler( );
		if( w.prev ) {
			w.prev->next = w.next;
		} else {
			s.waiting_head = w.next;
		}
		if( w.next ) {
			w.next->prev = w.prev;
		} else {
			s.waiting_tail = w.prev;
		}
		w.prev = nullptr;
		w.next = nullptr;
		--s.waiting_count;
		if( w.counted ) {
			--s.counted_waiting;
		}
	}

	// With the scheduler's mutex locked, wakes what waits for subject, which looks
	// again
	void wake_locked( void const *subject ) {
		for( auto *w = the_scheduler( ).waiting_head; w; w = w->next ) {
			if( w->wake and ( w->subject == subject or not w->subject ) ) {
				w->wake->notify_one( );
			}
		}
	}

	void wake( void const *subject ) {
		auto const lock = std::lock_guard( the_scheduler( ).mutex );
		wake_locked( subject );
	}

	void wake_channel_waiter( waiter const *w );

	// A token was cancelled, or has a new time to be
	void wake_all( ) {
		auto &s = the_scheduler( );
		auto const lock = std::lock_guard( s.mutex );
		for( auto *w = s.waiting_head; w; w = w->next ) {
			if( w->wake ) {
				w->wake->notify_one( );
			} else {
				wake_channel_waiter( w );
			}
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
		// Check ready BEFORE active: a waking channel waiter clears active before
		// mutating enqueue_pos/dequeue_pos, so reading in reverse order guarantees
		// we cannot observe old active==true with new ready==false
		if( w.ready( w.context ) ) {
			return false;
		}
		return w.active.load( std::memory_order_acquire );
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
		// Mirrored atomics for O(1) lock-free rejection in check_locked
		std::atomic<std::size_t> m_queued_count{ 0 };
		std::atomic<std::size_t> m_busy_count{ 0 };

		void sync_counts_locked( ) {
			m_queued_count.store( m_queue.size( ), std::memory_order_release );
			m_busy_count.store( m_threads - m_idle, std::memory_order_release );
		}

		// With the mutex locked.  Reserves a thread slot so the OS thread can be
		// spawned outside the mutex
		bool reserve_thread_locked( ) {
			if( m_queue.size( ) <= m_idle or m_threads >= m_limit + m_blocked ) {
				return false;
			}
			++m_threads;
			sync_counts_locked( );
			return true;
		}

		void spawn_reserved_thread( ) {
			try {
				std::thread( [this] { work( ); } ).detach( );
			} catch( std::system_error const & ) {
				auto const lock = std::lock_guard( m_mutex );
				--m_threads;
				sync_counts_locked( );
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
						sync_counts_locked( );
						lock.unlock( );
						check_for_deadlock( );
						return;
					}
					++m_idle;
					sync_counts_locked( );
					// It no longer counts as busy, so the others can be all stuck
					lock.unlock( );
					check_for_deadlock( );
					lock.lock( );
					if( m_queue.empty( ) ) {
						m_added.wait( lock );
					}
					--m_idle;
					sync_counts_locked( );
				}
				auto *t = m_queue.front( );
				m_queue.pop_front( );
				sync_counts_locked( );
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
			bool spawn = false;
			{
				auto const lock = std::lock_guard( m_mutex );
				m_queue.push_back( t );
				sync_counts_locked( );
				spawn = reserve_thread_locked( );
			}
			m_added.notify_one( );
			if( spawn ) {
				spawn_reserved_thread( );
			}
		}

		// Around waiting.  A task that has not started can be what ends the wait,
		// and needs a thread even when every thread of the pool waits
		void begin_blocked( ) {
			if( in_pool_thread ) {
				bool spawn = false;
				{
					auto const lock = std::lock_guard( m_mutex );
					++m_blocked;
					spawn = reserve_thread_locked( );
				}
				if( spawn ) {
					spawn_reserved_thread( );
				}
			}
		}

		void end_blocked( ) {
			if( in_pool_thread ) {
				auto const lock = std::lock_guard( m_mutex );
				--m_blocked;
			}
		}

		// Quick lock-free check whether deadlock is currently impossible
		bool can_make_progress( std::size_t counted_waiting ) const {
			if( m_queued_count.load( std::memory_order_acquire ) > 0 ) {
				return true;
			}
			return counted_waiting < m_busy_count.load( std::memory_order_acquire ) + 1;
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
		auto const &s = the_scheduler( );
		if( s.counted_waiting == 0 or the_pool( ).can_make_progress( s.counted_waiting ) ) {
			return;
		}
		auto const busy = the_pool( ).busy_threads( );
		if( busy < 0 or s.counted_waiting < static_cast<std::size_t>( busy + 1 ) ) {
			return;
		}
		auto stuck = std::size_t{ 0 };
		for( auto const *w = s.waiting_head; w; w = w->next ) {
			if( w->counted and is_stuck( *w ) ) {
				++stuck;
			}
		}
		if( stuck == static_cast<std::size_t>( busy + 1 ) ) {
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

	void register_waiter( waiter &w ) {
		auto const lock = std::lock_guard( the_scheduler( ).mutex );
		link_waiter_locked( w );
		check_locked( );
	}

	void unregister_waiter( waiter &w ) {
		auto const lock = std::lock_guard( the_scheduler( ).mutex );
		unlink_waiter_locked( w );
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
		auto cv = std::condition_variable{ };
		auto self = waiter{ .wake = &cv,
		                    .subject = subject,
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
		lock.unlock( );
		the_pool( ).begin_blocked( );
		lock.lock( );
		link_waiter_locked( self );
		check_locked( );
		auto found = outcome( );
		while( not found.first ) {
			auto const until = std::min( { time, cancel_time( tokens[0] ), cancel_time( tokens[1] ) } );
			if( until == never ) {
				cv.wait( lock );
			} else {
				(void)cv.wait_until(
				  lock, std::chrono::steady_clock::time_point( std::chrono::nanoseconds( until ) ) );
			}
			found = outcome( );
		}
		unlink_waiter_locked( self );
		lock.unlock( );
		the_pool( ).end_blocked( );
		lock.lock( );
		return found.second;
	}

	// What a channel operation gives.  The library uses the same numbers
	enum class channel_result : std::int64_t { done = 0, closed = 1, cancelled = 2, timed_out = 3 };

	// Give competing workers time to advance the ring before retrying a lost claim.
	void pause_after_failed_claim( ) {
		for( int i = 0; i < 64; ++i ) {
			cpu_relax( );
		}
	}

	// Bounded lock-free MPMC ring (Vyukov sequence-numbered slots) with a
	// per-channel mutex and condition variables used only when a thread must
	// block.  The top bit of enqueue_pos records that no Receiver remains, so
	// senders commit atomically with respect to closure.
	struct channel {
		static constexpr std::size_t closed_bit = std::size_t{ 1 } << ( sizeof( std::size_t ) * 8 - 1 );

		std::size_t const capacity;
		std::size_t const mask;
		std::size_t const size;
		std::size_t const align;
		std::byte *const slots;
		std::atomic<std::size_t> *const seqs;
		std::uint64_t number = 0;

		alignas( 64 ) std::atomic<std::size_t> enqueue_pos{ 0 };
		alignas( 64 ) std::atomic<std::size_t> dequeue_pos{ 0 };

		alignas( 64 ) std::atomic<std::size_t> senders{ 1 };
		std::atomic<std::size_t> receivers{ 1 };
		// The ends, and the last Receiver while it destroys what is left.  The
		// channel is freed when there are none
		std::atomic<std::size_t> references{ 2 };
		std::atomic<std::size_t> waiting_senders{ 0 };
		std::atomic<std::size_t> waiting_receivers{ 0 };

		alignas( 64 ) std::mutex mutex{ };
		std::condition_variable send_cv{ };
		std::condition_variable recv_cv{ };
		// With the mutex locked: how many were woken and have not looked since.
		// Each takes a value or a slot when it does, so no more need waking
		std::size_t pending_senders = 0;
		std::size_t pending_receivers = 0;

		enum class enqueue_status { ok, full, closed };

		[[nodiscard]] std::size_t slot_index( std::size_t pos ) const {
			if( capacity == 1 ) {
				return 0;
			}
			return mask != 0 ? ( pos & mask ) : ( pos % capacity );
		}

		[[nodiscard]] std::byte *slot_at( std::size_t index ) const {
			return slots + index * size;
		}

		void copy_to_slot( std::size_t index, void const *item ) const {
			auto *const dst = slot_at( index );
			if( size == sizeof( std::int64_t ) ) {
				std::memcpy( dst, item, sizeof( std::int64_t ) );
			} else {
				std::memcpy( dst, item, size );
			}
		}

		void copy_from_slot( std::size_t index, void *out ) const {
			auto const *const src = slot_at( index );
			if( size == sizeof( std::int64_t ) ) {
				std::memcpy( out, src, sizeof( std::int64_t ) );
			} else {
				std::memcpy( out, src, size );
			}
		}

		enqueue_status try_enqueue( void const *item ) {
			auto pos = enqueue_pos.load( std::memory_order_relaxed );
			while( true ) {
				if( ( pos & closed_bit ) != 0 ) {
					return enqueue_status::closed;
				}
				auto const index = slot_index( pos );
				auto &s = seqs[index];
				auto const seq = s.load( std::memory_order_acquire );
				auto const expected = pos * 2;
				auto const diff = static_cast<std::ptrdiff_t>( seq ) - static_cast<std::ptrdiff_t>( expected );
				if( diff == 0 ) {
					if( enqueue_pos.compare_exchange_weak( pos, pos + 1, std::memory_order_release,
					                                       std::memory_order_relaxed ) ) {
						copy_to_slot( index, item );
						s.store( expected + 1, std::memory_order_seq_cst );
						return enqueue_status::ok;
					}
					pause_after_failed_claim( );
				} else if( diff < 0 ) {
					return enqueue_status::full;
				} else {
					pos = enqueue_pos.load( std::memory_order_relaxed );
				}
			}
		}

		bool try_dequeue( void *out ) {
			auto pos = dequeue_pos.load( std::memory_order_relaxed );
			while( true ) {
				auto const index = slot_index( pos );
				auto &s = seqs[index];
				auto const seq = s.load( std::memory_order_acquire );
				auto const expected = pos * 2 + 1;
				auto const diff = static_cast<std::ptrdiff_t>( seq ) - static_cast<std::ptrdiff_t>( expected );
				if( diff == 0 ) {
					if( dequeue_pos.compare_exchange_weak( pos, pos + 1, std::memory_order_release,
					                                       std::memory_order_relaxed ) ) {
						copy_from_slot( index, out );
						s.store( ( pos + capacity ) * 2, std::memory_order_seq_cst );
						return true;
					}
					pause_after_failed_claim( );
				} else if( diff < 0 ) {
					return false;
				} else {
					pos = dequeue_pos.load( std::memory_order_relaxed );
				}
			}
		}

		// Whether the oldest value, or the next slot to fill, can be used.  A
		// position is claimed before its value is copied, so the positions alone
		// do not tell.  The sequence is loaded seq_cst, as a waiter counts itself
		// before it looks, and the other side publishes before it reads the count
		[[nodiscard]] bool has_item( ) const {
			auto const pos = dequeue_pos.load( std::memory_order_acquire );
			auto const seq = seqs[slot_index( pos )].load( std::memory_order_seq_cst );
			return static_cast<std::ptrdiff_t>( seq ) - static_cast<std::ptrdiff_t>( pos * 2 + 1 ) >= 0;
		}

		[[nodiscard]] bool has_space( ) const {
			auto const pos = enqueue_pos.load( std::memory_order_acquire ) & ~closed_bit;
			auto const seq = seqs[slot_index( pos )].load( std::memory_order_seq_cst );
			return static_cast<std::ptrdiff_t>( seq ) - static_cast<std::ptrdiff_t>( pos * 2 ) >= 0;
		}

		[[nodiscard]] std::size_t queued_count( ) const {
			auto const enq = enqueue_pos.load( std::memory_order_acquire ) & ~closed_bit;
			auto const deq = dequeue_pos.load( std::memory_order_acquire );
			return enq >= deq ? std::min( enq - deq, capacity ) : 0;
		}

		// With the mutex locked, whether to notify one more that waits.  When it
		// gives true the caller does
		[[nodiscard]] bool claim_receiver_wake( ) {
			if( waiting_receivers.load( std::memory_order_relaxed ) <= pending_receivers or
			    queued_count( ) <= pending_receivers ) {
				return false;
			}
			++pending_receivers;
			return true;
		}

		[[nodiscard]] bool claim_sender_wake( ) {
			if( waiting_senders.load( std::memory_order_relaxed ) <= pending_senders or
			    capacity - queued_count( ) <= pending_senders ) {
				return false;
			}
			++pending_senders;
			return true;
		}

		void wake_one_receiver( ) {
			if( waiting_receivers.load( std::memory_order_seq_cst ) > 0 ) {
				bool notify = false;
				{
					auto const lock = std::lock_guard( mutex );
					notify = claim_receiver_wake( );
				}
				if( notify ) {
					recv_cv.notify_one( );
				}
			}
		}

		void wake_one_sender( ) {
			if( waiting_senders.load( std::memory_order_seq_cst ) > 0 ) {
				bool notify = false;
				{
					auto const lock = std::lock_guard( mutex );
					notify = claim_sender_wake( );
				}
				if( notify ) {
					send_cv.notify_one( );
				}
			}
		}

		// After a value is sent or received.  The other side has something to
		// do, and so can the next on the same side: one that finished before the
		// oldest woke a waiter that found nothing
		void sent( ) {
			wake_one_receiver( );
			if( waiting_senders.load( std::memory_order_seq_cst ) > 0 and has_space( ) ) {
				wake_one_sender( );
			}
		}

		void received( ) {
			wake_one_sender( );
			if( waiting_receivers.load( std::memory_order_seq_cst ) > 0 and has_item( ) ) {
				wake_one_receiver( );
			}
		}
	};

	// Called with the scheduler's mutex locked.  Locking the channel's mutex
	// briefly guarantees the waiter is not between checking cancellation and
	// sleeping on the condition variable
	void wake_channel_waiter( waiter const *w ) {
		auto *const c = const_cast<channel *>( static_cast<channel const *>( w->subject ) );
		if( w->kind == wait_kind::send ) {
			{ auto const lock = std::lock_guard( c->mutex ); }
			c->send_cv.notify_all( );
		} else if( w->kind == wait_kind::receive ) {
			{ auto const lock = std::lock_guard( c->mutex ); }
			c->recv_cv.notify_all( );
		}
	}

	void destroy( channel *c ) {
		delete[] c->seqs;
		::operator delete( static_cast<void *>( c->slots ), std::align_val_t{ c->align } );
		delete c;
	}

	void report_deadlock( ) {
		// Enough to find the cause, when thousands of tasks are stuck
		constexpr std::size_t most_shown = 20;
		auto stuck = std::vector<waiter const *>( );
		for( auto const *w = the_scheduler( ).waiting_head; w; w = w->next ) {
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
			auto const queued_count = c->queued_count( );
			auto const sender_count = c->senders.load( std::memory_order_acquire );
			auto const receiver_count = c->receivers.load( std::memory_order_acquire );
			(void)std::fprintf( stderr, "Channel #%llu: %llu/%llu queued; %llu sender%s, %llu receiver%s\n",
			                    number( c->number ), number( queued_count ), number( c->capacity ),
			                    number( sender_count ), sender_count == 1 ? "" : "s", number( receiver_count ),
			                    receiver_count == 1 ? "" : "s" );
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

// For std.signal, which is written in Basically.  Waits as wait_for_event does,
// until the word is not zero
BASICALLY_EXPORT void basically_wait_for_word( void *token, std::int64_t time, std::int64_t *word ) {
	auto const set = []( void *context ) {
		return std::atomic_ref( *static_cast<std::int64_t *>( context ) ).load( ) != 0;
	};
	basically_runtime::wait_for_event( token, time, set, word );
}

BASICALLY_EXPORT void basically_wake_waiters( ) {
	basically_runtime::wake_waiters( );
}

BASICALLY_EXPORT void basically_cancelled_externally( void *token ) {
	basically_runtime::cancelled_externally( token );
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
	auto const max_bytes = static_cast<std::size_t>( std::numeric_limits<std::ptrdiff_t>::max( ) );
	if( capacity < 1 or size < 1 or align < 1 or
	    static_cast<std::size_t>( capacity ) > max_bytes / static_cast<std::size_t>( size ) or
	    static_cast<std::size_t>( capacity ) > max_bytes / sizeof( std::atomic<std::size_t> ) ) {
		return nullptr;
	}
	auto const count = static_cast<std::size_t>( capacity );
	auto const mask = ( count & ( count - 1 ) ) == 0 ? count - 1 : std::size_t{ 0 };
	auto const bytes = static_cast<std::size_t>( size );
	auto const alignment = static_cast<std::size_t>( align );
	auto *const slots = static_cast<std::byte *>( ::operator new( count * bytes, std::align_val_t{ alignment } ) );
	auto *const seqs = new std::atomic<std::size_t>[count];
	for( std::size_t i = 0; i < count; ++i ) {
		seqs[i].store( i * 2, std::memory_order_relaxed );
	}
	auto *const result = new channel{ count, mask, bytes, alignment, slots, seqs };
	result->number = channels_made.fetch_add( 1, std::memory_order_relaxed ) + 1;
	return result;
}

namespace {
	std::int64_t channel_send_impl( void *handle, void const *item, void *cancellation, std::int64_t time,
	                                bool is_duration ) {
		auto *const c = static_cast<channel *>( handle );
		auto const tokens = std::array<token const *, 2>{ current_token, static_cast<token *>( cancellation ) };
		if( is_cancelled( tokens[0] ) or is_cancelled( tokens[1] ) ) {
			return static_cast<std::int64_t>( channel_result::cancelled );
		}
		auto status = c->try_enqueue( item );
		if( status == channel::enqueue_status::ok ) {
			c->sent( );
			return static_cast<std::int64_t>( channel_result::done );
		}
		if( status == channel::enqueue_status::closed ) {
			return static_cast<std::int64_t>( channel_result::closed );
		}
		if( is_duration ) {
			if( time <= 0 ) {
				return static_cast<std::int64_t>( channel_result::timed_out );
			}
			time = time_after( time );
		} else if( time == 0 or ( time != never and now( ) >= time ) ) {
			return static_cast<std::int64_t>( channel_result::timed_out );
		}
	// Brief bounded spin before blocking when no other senders are queued
	if( c->waiting_senders.load( std::memory_order_relaxed ) == 0 ) {
		for( int spin = 0; spin < 64; ++spin ) {
			cpu_relax( );
			if( is_cancelled( tokens[0] ) or is_cancelled( tokens[1] ) ) {
				return static_cast<std::int64_t>( channel_result::cancelled );
			}
			status = c->try_enqueue( item );
			if( status == channel::enqueue_status::ok ) {
				c->sent( );
				return static_cast<std::int64_t>( channel_result::done );
			}
			if( status == channel::enqueue_status::closed ) {
				return static_cast<std::int64_t>( channel_result::closed );
			}
		}
	}
	auto self = waiter{ .subject = c,
	                    .tokens = tokens,
	                    .ready =
	                      []( void const *p ) {
		                      auto const *ch = static_cast<channel const *>( p );
		                      return ch->receivers.load( std::memory_order_acquire ) == 0 or ch->has_space( );
	                      },
	                    .context = c,
	                    .counted = counted_thread,
	                    .has_time_limit = time != never,
	                    .kind = wait_kind::send,
	                    .task_number = current_task,
	                    .is_main = main_thread };
	the_pool( ).begin_blocked( );
	register_waiter( self );
	auto result = channel_result::done;
	auto lock = std::unique_lock( c->mutex );
	c->waiting_senders.fetch_add( 1, std::memory_order_seq_cst );
	while( true ) {
		if( is_cancelled( tokens[0] ) or is_cancelled( tokens[1] ) ) {
			result = channel_result::cancelled;
			break;
		}
		if( c->receivers.load( std::memory_order_acquire ) == 0 ) {
			result = channel_result::closed;
			break;
		}
		if( c->has_space( ) ) {
			self.active.store( false, std::memory_order_release );
			status = c->try_enqueue( item );
			if( status == channel::enqueue_status::ok ) {
				result = channel_result::done;
				break;
			}
			if( status == channel::enqueue_status::closed ) {
				result = channel_result::closed;
				break;
			}
			self.active.store( true, std::memory_order_release );
			lock.unlock( );
			check_for_deadlock( );
			lock.lock( );
			if( c->pending_senders > 0 ) {
				--c->pending_senders;
			}
			continue;
		}
		if( time != never and now( ) >= time ) {
			result = channel_result::timed_out;
			break;
		}
		auto const until = std::min( { time, cancel_time( tokens[0] ), cancel_time( tokens[1] ) } );
		if( until == never ) {
			c->send_cv.wait( lock );
		} else {
			(void)c->send_cv.wait_until(
			  lock, std::chrono::steady_clock::time_point( std::chrono::nanoseconds( until ) ) );
		}
		if( c->pending_senders > 0 ) {
			--c->pending_senders;
		}
	}
	self.active.store( false, std::memory_order_release );
	auto const remaining_senders = c->waiting_senders.fetch_sub( 1, std::memory_order_relaxed ) - 1;
	bool const wake_receiver = result == channel_result::done and c->claim_receiver_wake( );
	bool const handoff_sender =
	  result != channel_result::closed and remaining_senders > 0 and c->has_space( ) and c->claim_sender_wake( );
	lock.unlock( );
	if( wake_receiver ) {
		c->recv_cv.notify_one( );
	}
	if( handoff_sender ) {
		c->send_cv.notify_one( );
	}
	unregister_waiter( self );
	the_pool( ).end_blocked( );
	return static_cast<std::int64_t>( result );
}

	std::int64_t channel_receive_impl( void *handle, void *out, void *cancellation, std::int64_t time,
	                                   bool is_duration ) {
		auto *const c = static_cast<channel *>( handle );
		auto const tokens = std::array<token const *, 2>{ current_token, static_cast<token *>( cancellation ) };
		if( is_cancelled( tokens[0] ) or is_cancelled( tokens[1] ) ) {
			return static_cast<std::int64_t>( channel_result::cancelled );
		}
		if( c->try_dequeue( out ) ) {
			c->received( );
			return static_cast<std::int64_t>( channel_result::done );
		}
		if( c->senders.load( std::memory_order_acquire ) == 0 ) {
			if( c->try_dequeue( out ) ) {
				c->received( );
				return static_cast<std::int64_t>( channel_result::done );
			}
			return static_cast<std::int64_t>( channel_result::closed );
		}
		if( is_duration ) {
			if( time <= 0 ) {
				return static_cast<std::int64_t>( channel_result::timed_out );
			}
			time = time_after( time );
		} else if( time == 0 or ( time != never and now( ) >= time ) ) {
			return static_cast<std::int64_t>( channel_result::timed_out );
		}
	// Brief bounded spin before blocking when no other receivers are queued
	if( c->waiting_receivers.load( std::memory_order_relaxed ) == 0 ) {
		for( int spin = 0; spin < 64; ++spin ) {
			cpu_relax( );
			if( is_cancelled( tokens[0] ) or is_cancelled( tokens[1] ) ) {
				return static_cast<std::int64_t>( channel_result::cancelled );
			}
			if( c->try_dequeue( out ) ) {
				c->received( );
				return static_cast<std::int64_t>( channel_result::done );
			}
			if( c->senders.load( std::memory_order_acquire ) == 0 ) {
				if( c->try_dequeue( out ) ) {
					c->received( );
					return static_cast<std::int64_t>( channel_result::done );
				}
				return static_cast<std::int64_t>( channel_result::closed );
			}
		}
	}
	auto self = waiter{ .subject = c,
	                    .tokens = tokens,
	                    .ready =
	                      []( void const *p ) {
		                      auto const *ch = static_cast<channel const *>( p );
		                      return ch->has_item( ) or ch->senders.load( std::memory_order_acquire ) == 0;
	                      },
	                    .context = c,
	                    .counted = counted_thread,
	                    .has_time_limit = time != never,
	                    .kind = wait_kind::receive,
	                    .task_number = current_task,
	                    .is_main = main_thread };
	the_pool( ).begin_blocked( );
	register_waiter( self );
	auto result = channel_result::done;
	auto lock = std::unique_lock( c->mutex );
	c->waiting_receivers.fetch_add( 1, std::memory_order_seq_cst );
	while( true ) {
		if( is_cancelled( tokens[0] ) or is_cancelled( tokens[1] ) ) {
			result = channel_result::cancelled;
			break;
		}
		if( c->has_item( ) ) {
			self.active.store( false, std::memory_order_release );
			if( c->try_dequeue( out ) ) {
				result = channel_result::done;
				break;
			}
			self.active.store( true, std::memory_order_release );
			lock.unlock( );
			check_for_deadlock( );
			lock.lock( );
			if( c->pending_receivers > 0 ) {
				--c->pending_receivers;
			}
			continue;
		}
		if( c->senders.load( std::memory_order_acquire ) == 0 ) {
			self.active.store( false, std::memory_order_release );
			if( c->try_dequeue( out ) ) {
				result = channel_result::done;
			} else {
				result = channel_result::closed;
			}
			break;
		}
		if( time != never and now( ) >= time ) {
			result = channel_result::timed_out;
			break;
		}
		auto const until = std::min( { time, cancel_time( tokens[0] ), cancel_time( tokens[1] ) } );
		if( until == never ) {
			c->recv_cv.wait( lock );
		} else {
			(void)c->recv_cv.wait_until(
			  lock, std::chrono::steady_clock::time_point( std::chrono::nanoseconds( until ) ) );
		}
		if( c->pending_receivers > 0 ) {
			--c->pending_receivers;
		}
	}
	self.active.store( false, std::memory_order_release );
	auto const remaining_receivers = c->waiting_receivers.fetch_sub( 1, std::memory_order_relaxed ) - 1;
	bool const wake_sender = result == channel_result::done and c->claim_sender_wake( );
	bool const handoff_receiver =
	  result != channel_result::closed and remaining_receivers > 0 and c->has_item( ) and c->claim_receiver_wake( );
	lock.unlock( );
	if( wake_sender ) {
		c->send_cv.notify_one( );
	}
	if( handoff_receiver ) {
		c->recv_cv.notify_one( );
	}
	unregister_waiter( self );
	the_pool( ).end_blocked( );
	return static_cast<std::int64_t>( result );
	}
} // namespace

// Waits for room, then copies the value at item in.  When it gives anything but
// done, the value is still the caller's
BASICALLY_EXPORT std::int64_t basically_channel_send( void *handle, void const *item, void *cancellation,
                                                      std::int64_t time ) {
	return channel_send_impl( handle, item, cancellation, time, false );
}

// Same as basically_channel_send, but takes a relative duration in nanoseconds
// so fast-path hits avoid reading the steady clock
BASICALLY_EXPORT std::int64_t basically_channel_send_for( void *handle, void const *item, void *cancellation,
                                                          std::int64_t duration ) {
	return channel_send_impl( handle, item, cancellation, duration, true );
}

// Waits for a value, then moves it to out.  closed when there is none and can be
// no more
BASICALLY_EXPORT std::int64_t basically_channel_receive( void *handle, void *out, void *cancellation,
                                                         std::int64_t time ) {
	return channel_receive_impl( handle, out, cancellation, time, false );
}

// Same as basically_channel_receive, but takes a relative duration in
// nanoseconds so fast-path hits avoid reading the steady clock
BASICALLY_EXPORT std::int64_t basically_channel_receive_for( void *handle, void *out, void *cancellation,
                                                             std::int64_t duration ) {
	return channel_receive_impl( handle, out, cancellation, duration, true );
}

// Whether no Receiver is left
BASICALLY_EXPORT bool basically_channel_sender_is_closed( void *handle ) {
	auto *const c = static_cast<channel *>( handle );
	return c->receivers.load( std::memory_order_acquire ) == 0;
}

// Whether no Sender is left, and nothing is left to receive
BASICALLY_EXPORT bool basically_channel_receiver_is_closed( void *handle ) {
	auto *const c = static_cast<channel *>( handle );
	if( c->senders.load( std::memory_order_acquire ) != 0 ) {
		return false;
	}
	return c->queued_count( ) == 0;
}

// A copy of a Sender
BASICALLY_EXPORT void basically_channel_retain_sender( void *handle ) {
	auto *const c = static_cast<channel *>( handle );
	c->senders.fetch_add( 1, std::memory_order_relaxed );
	c->references.fetch_add( 1, std::memory_order_relaxed );
}

// A copy of a Receiver
BASICALLY_EXPORT void basically_channel_retain_receiver( void *handle ) {
	auto *const c = static_cast<channel *>( handle );
	c->receivers.fetch_add( 1, std::memory_order_relaxed );
	c->references.fetch_add( 1, std::memory_order_relaxed );
}

// A Sender is closed or destroyed
BASICALLY_EXPORT void basically_channel_release_sender( void *handle ) {
	auto *const c = static_cast<channel *>( handle );
	if( c->senders.fetch_sub( 1, std::memory_order_seq_cst ) == 1 ) {
		bool has_waiters = false;
		{
			auto const lock = std::lock_guard( c->mutex );
			has_waiters = c->waiting_receivers.load( std::memory_order_relaxed ) > 0;
		}
		if( has_waiters ) {
			c->recv_cv.notify_all( );
		}
	}
	if( c->references.fetch_sub( 1, std::memory_order_acq_rel ) == 1 ) {
		destroy( c );
	}
}

// A Receiver is closed or destroyed.  True when it was the last: the caller then
// takes what is left with basically_channel_discard, to destroy it, and calls
// basically_channel_free
BASICALLY_EXPORT bool basically_channel_release_receiver( void *handle ) {
	auto *const c = static_cast<channel *>( handle );
	if( c->receivers.fetch_sub( 1, std::memory_order_seq_cst ) == 1 ) {
		c->enqueue_pos.fetch_or( channel::closed_bit, std::memory_order_seq_cst );
		bool has_waiters = false;
		{
			auto const lock = std::lock_guard( c->mutex );
			has_waiters = c->waiting_senders.load( std::memory_order_relaxed ) > 0;
		}
		if( has_waiters ) {
			c->send_cv.notify_all( );
		}
		return true;
	}
	// The last Receiver can have gone, and freed its reference, since
	if( c->references.fetch_sub( 1, std::memory_order_acq_rel ) == 1 ) {
		destroy( c );
	}
	return false;
}

// Moves a value that no Receiver is left for to out, or gives false
BASICALLY_EXPORT bool basically_channel_discard( void *handle, void *out ) {
	auto *const c = static_cast<channel *>( handle );
	auto const final_enq = c->enqueue_pos.load( std::memory_order_acquire ) & ~channel::closed_bit;
	auto const pos = c->dequeue_pos.load( std::memory_order_relaxed );
	if( pos >= final_enq ) {
		return false;
	}
	auto const index = c->slot_index( pos );
	auto &s = c->seqs[index];
	// Wait for any sender that committed before close to finish copying its slot
	while( s.load( std::memory_order_acquire ) != pos * 2 + 1 ) {
		cpu_relax( );
	}
	c->copy_from_slot( index, out );
	c->dequeue_pos.store( pos + 1, std::memory_order_relaxed );
	return true;
}

// Ends what the last Receiver does
BASICALLY_EXPORT void basically_channel_free( void *handle ) {
	auto *const c = static_cast<channel *>( handle );
	if( c->references.fetch_sub( 1, std::memory_order_acq_rel ) == 1 ) {
		destroy( c );
	}
}
