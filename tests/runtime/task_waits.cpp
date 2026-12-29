// The runtime's waits for tasks and channels: the deadlock check, what ends a
// wait, and channels.
// Includes the runtime's source, as the wait function is not part of its
// interface.  Takes the name of a case, and prints ok when it passes.  A case
// that has to be a deadlock passes when the runtime reports one and stops

#include "basically_tasks.cpp"

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string_view>

#define CHECK( ... ) \
	check( static_cast<bool>( __VA_ARGS__ ), #__VA_ARGS__, __LINE__ )

namespace {
	// Not assert, which a release build leaves out
	void check( bool passed, char const *what, int line ) {
		if( not passed ) {
			(void)std::fprintf( stderr, "failed, line %d: %s\n", line, what );
			std::_Exit( 1 );
		}
	}

	constexpr auto short_time = std::int64_t{ 50'000'000 };

	std::atomic<bool> flag{ false };

	// Waits for the flag, as a wait for a channel will
	wait_result await_flag( token const *extra = nullptr,
	                        std::int64_t time = never ) {
		auto lock = std::unique_lock( the_scheduler( ).mutex );
		return wait_in( lock, &flag, time, { current_token, extra }, [] {
			return flag.load( );
		} );
	}

	void set_flag( ) {
		flag = true;
		wake( &flag );
	}

	// What a task calls is its block
	using body_function = void ( * )( );

	void entry( void *block, std::int32_t op ) {
		if( op == static_cast<std::int32_t>( operation::run ) ) {
			// The tag of its error comes first, which is 0 for none
			static_cast<void **>( block )[0] = nullptr;
			reinterpret_cast<body_function *>( block )[1]( );
		}
	}

	// A task with a token of its own, which is not started
	void *make_task( body_function body ) {
		auto *const t =
		  basically_task_new( entry, 2 * sizeof( void * ), alignof( void * ) );
		reinterpret_cast<body_function *>( basically_task_block( t ) )[1] = body;
		auto *const c = basically_token_new( nullptr );
		basically_task_set_token( t, c );
		basically_token_release( c );
		return t;
	}

	void *start_task( body_function body ) {
		auto *const t = make_task( body );
		basically_task_start( t );
		return t;
	}

	void join( void *t ) {
		basically_task_wait( t );
		basically_task_free( t );
	}

	void block_on_flag( ) {
		(void)await_flag( );
	}

	// More tasks that wait than there are threads
	std::vector<void *> start_blocked_tasks( ) {
		auto result = std::vector<void *>( );
		for( std::int64_t n = 0; n < 3 * basically_task_threads( ); ++n ) {
			result.push_back( start_task( block_on_flag ) );
		}
		return result;
	}

	// Deadlocks

	void main_alone( ) {
		(void)await_flag( );
	}

	void task_blocked( ) {
		join( start_task( block_on_flag ) );
	}

	void many_blocked( ) {
		for( auto *t : start_blocked_tasks( ) ) {
			join( t );
		}
	}

	void detached_blocked( ) {
		basically_task_detach( make_task( block_on_flag ) );
		(void)await_flag( );
	}

	// Not deadlocks

	// The task that wakes the others is queued behind them
	void queued_task_wakes( ) {
		auto tasks = start_blocked_tasks( );
		tasks.push_back( start_task( [] {
			basically_token_sleep( nullptr, short_time );
			set_flag( );
		} ) );
		for( auto *t : tasks ) {
			join( t );
		}
	}

	// Main waits at once for a task given to an idle thread, which has not woken
	// for it yet
	void queued_task_counts( ) {
		for( int n = 0; n < 200; ++n ) {
			flag = false;
			auto *const t = start_task( set_flag );
			CHECK( await_flag( ) == wait_result::ready );
			join( t );
			// Lets the thread go idle again
			std::this_thread::sleep_for( std::chrono::microseconds( 200 ) );
		}
	}

	void time_limit( ) {
		CHECK( await_flag( nullptr, time_after( short_time ) ) ==
		       wait_result::timed_out );
	}

	void token_deadline( ) {
		auto *const c = basically_token_new( nullptr );
		basically_token_cancel_at( c, time_after( short_time ) );
		CHECK( await_flag( static_cast<token *>( c ) ) == wait_result::cancelled );
		basically_token_release( c );
	}

	// As a signal cancels a token, from a thread the check does not count
	void cancelled_from_outside( ) {
		auto *const c = basically_token_new( nullptr );
		basically_runtime::cancelled_externally( c );
		auto *const child = basically_token_new( c );
		auto other = std::thread( [c] {
			std::this_thread::sleep_for( std::chrono::nanoseconds( short_time ) );
			basically_token_cancel_at( c, 0 );
		} );
		CHECK( await_flag( static_cast<token *>( child ) ) ==
		       wait_result::cancelled );
		other.join( );
		basically_token_release( child );
		basically_token_release( c );
	}

	std::atomic<bool> running{ false };
	std::atomic<bool> was_cancelled{ false };

	// Dropping a task ends the wait it is in, which watches its token
	void drop_cancels_wait( ) {
		for( int n = 0; n < 200; ++n ) {
			running = false;
			was_cancelled = false;
			auto *const t = start_task( [] {
				running = true;
				was_cancelled = await_flag( ) == wait_result::cancelled;
			} );
			while( not running ) {
				std::this_thread::yield( );
			}
			basically_task_drop( t );
			CHECK( was_cancelled );
		}
	}

	// A task that the waiting thread runs has its own token while it does, and
	// the one before is back after
	void inline_task_token( ) {
		static token const *inner = nullptr;
		auto *const t = make_task( [] {
			inner = current_token;
		} );
		auto *const expected = basically_task_token( t );
		basically_task_wait( t );
		CHECK( inner == expected );
		CHECK( current_token == nullptr );
		basically_task_free( t );
		basically_token_release( expected );
	}

	// Channels, of Int64 values

	// What a channel operation gives
	constexpr auto code( channel_result r ) {
		return static_cast<std::int64_t>( r );
	}

	void *channel_under_test = nullptr;
	void *other_channel = nullptr;

	void *new_channel( std::int64_t capacity ) {
		auto *const result = basically_channel_new(
		  capacity, sizeof( std::int64_t ), alignof( std::int64_t ) );
		CHECK( result );
		return result;
	}

	std::int64_t send( void *c, std::int64_t value, std::int64_t time = never,
	                   void *cancellation = nullptr ) {
		return basically_channel_send( c, &value, cancellation, time );
	}

	std::int64_t receive( void *c, std::int64_t &value, std::int64_t time = never,
	                      void *cancellation = nullptr ) {
		return basically_channel_receive( c, &value, cancellation, time );
	}

	// As the library does it, giving what was left
	std::vector<std::int64_t> release_receiver( void *c ) {
		auto result = std::vector<std::int64_t>( );
		if( basically_channel_release_receiver( c ) ) {
			auto value = std::int64_t{ };
			while( basically_channel_discard( c, &value ) ) {
				result.push_back( value );
			}
			basically_channel_free( c );
		}
		return result;
	}

	// Order is kept as the ring goes round, and after the last Sender what is
	// there is still received
	void channel_order( ) {
		channel_under_test = new_channel( 3 );
		auto *const producer = start_task( [] {
			for( std::int64_t n = 0; n < 100; ++n ) {
				CHECK( send( channel_under_test, n ) == code( channel_result::done ) );
			}
			basically_channel_release_sender( channel_under_test );
		} );
		auto value = std::int64_t{ };
		for( std::int64_t n = 0; n < 100; ++n ) {
			CHECK( receive( channel_under_test, value ) ==
			       code( channel_result::done ) );
			CHECK( value == n );
		}
		CHECK( receive( channel_under_test, value ) ==
		       code( channel_result::closed ) );
		CHECK( basically_channel_receiver_is_closed( channel_under_test ) );
		join( producer );
		CHECK( release_receiver( channel_under_test ).empty( ) );
	}

	// A sender that waits is woken when the last Receiver goes, which gets what
	// was not received
	void channel_no_receivers( ) {
		channel_under_test = new_channel( 2 );
		basically_channel_retain_receiver( channel_under_test );
		CHECK( send( channel_under_test, 1 ) == code( channel_result::done ) );
		CHECK( send( channel_under_test, 2 ) == code( channel_result::done ) );
		auto *const producer = start_task( [] {
			CHECK( send( channel_under_test, 3 ) == code( channel_result::closed ) );
			CHECK( basically_channel_sender_is_closed( channel_under_test ) );
			basically_channel_release_sender( channel_under_test );
		} );
		CHECK( release_receiver( channel_under_test ).empty( ) );
		CHECK( not basically_channel_sender_is_closed( channel_under_test ) );
		CHECK( release_receiver( channel_under_test ) ==
		       std::vector<std::int64_t>{ 1, 2 } );
		join( producer );
	}

	void channel_copied_senders( ) {
		channel_under_test = new_channel( 4 );
		basically_channel_retain_sender( channel_under_test );
		basically_channel_release_sender( channel_under_test );
		auto value = std::int64_t{ };
		CHECK( receive( channel_under_test, value, 0 ) ==
		       code( channel_result::timed_out ) );
		CHECK( not basically_channel_receiver_is_closed( channel_under_test ) );
		CHECK( send( channel_under_test, 7 ) == code( channel_result::done ) );
		basically_channel_release_sender( channel_under_test );
		// Closed, but not until what is there is received
		CHECK( not basically_channel_receiver_is_closed( channel_under_test ) );
		CHECK( receive( channel_under_test, value, 0 ) ==
		       code( channel_result::done ) );
		CHECK( value == 7 );
		CHECK( receive( channel_under_test, value, 0 ) ==
		       code( channel_result::closed ) );
		CHECK( release_receiver( channel_under_test ).empty( ) );
	}

	void channel_time_limits( ) {
		channel_under_test = new_channel( 1 );
		auto value = std::int64_t{ };
		CHECK( receive( channel_under_test, value, time_after( short_time ) ) ==
		       code( channel_result::timed_out ) );
		// With no time, one that can be done still is
		CHECK( send( channel_under_test, 1, 0 ) == code( channel_result::done ) );
		CHECK( send( channel_under_test, 2, 0 ) ==
		       code( channel_result::timed_out ) );
		CHECK( send( channel_under_test, 2, time_after( short_time ) ) ==
		       code( channel_result::timed_out ) );
		CHECK( receive( channel_under_test, value, 0 ) ==
		       code( channel_result::done ) );
		CHECK( value == 1 );
		// Relative-duration entry points (lazy deadline on slow path)
		auto item = std::int64_t{ 42 };
		CHECK( basically_channel_receive_for( channel_under_test, &value, nullptr,
		                                      0 ) ==
		       code( channel_result::timed_out ) );
		CHECK( basically_channel_receive_for( channel_under_test, &value, nullptr,
		                                      -10 ) ==
		       code( channel_result::timed_out ) );
		CHECK( basically_channel_receive_for( channel_under_test, &value, nullptr,
		                                      short_time ) ==
		       code( channel_result::timed_out ) );
		CHECK( basically_channel_send_for( channel_under_test, &item, nullptr,
		                                   0 ) == code( channel_result::done ) );
		CHECK( basically_channel_send_for( channel_under_test, &item, nullptr,
		                                   -10 ) ==
		       code( channel_result::timed_out ) );
		CHECK( basically_channel_send_for( channel_under_test, &item, nullptr,
		                                   short_time ) ==
		       code( channel_result::timed_out ) );
		CHECK( basically_channel_receive_for( channel_under_test, &value, nullptr,
		                                      short_time ) ==
		       code( channel_result::done ) );
		CHECK( value == 42 );
		basically_channel_release_sender( channel_under_test );
		(void)release_receiver( channel_under_test );
	}

	// A cancelled operation does nothing, also when it could be done
	void channel_cancelled( ) {
		channel_under_test = new_channel( 2 );
		auto *const c = basically_token_new( nullptr );
		CHECK( send( channel_under_test, 1 ) == code( channel_result::done ) );
		basically_token_cancel_at( c, 0 );
		auto value = std::int64_t{ };
		CHECK( send( channel_under_test, 2, never, c ) ==
		       code( channel_result::cancelled ) );
		CHECK( receive( channel_under_test, value, never, c ) ==
		       code( channel_result::cancelled ) );
		basically_channel_release_sender( channel_under_test );
		CHECK( release_receiver( channel_under_test ) ==
		       std::vector<std::int64_t>{ 1 } );
		basically_token_release( c );
	}

	// Dropping a task ends its wait for a channel, without it being given a token
	void channel_drop_cancels( ) {
		channel_under_test = new_channel( 1 );
		running = false;
		auto *const t = start_task( [] {
			running = true;
			auto value = std::int64_t{ };
			was_cancelled = receive( channel_under_test, value ) ==
			                code( channel_result::cancelled );
		} );
		while( not running ) {
			std::this_thread::yield( );
		}
		basically_task_drop( t );
		CHECK( was_cancelled );
		basically_channel_release_sender( channel_under_test );
		(void)release_receiver( channel_under_test );
	}

	std::atomic<std::int64_t> total{ 0 };
	[[maybe_unused]] std::atomic<std::int64_t> producers_left{ 0 };

	// More producers and consumers than threads, and fewer slots than either.
	// Each value is received once
	void channel_many( ) {
		constexpr std::int64_t each = 200;
		auto const workers = 2 * basically_task_threads( );
		channel_under_test = new_channel( 2 );
		auto tasks = std::vector<void *>( );
		for( std::int64_t n = 0; n < workers; ++n ) {
			basically_channel_retain_sender( channel_under_test );
			basically_channel_retain_receiver( channel_under_test );
			tasks.push_back( start_task( [] {
				auto value = std::int64_t{ };
				while( receive( channel_under_test, value ) ==
				       code( channel_result::done ) ) {
					total += value;
				}
				(void)release_receiver( channel_under_test );
			} ) );
			tasks.push_back( start_task( [] {
				for( std::int64_t v = 1; v <= each; ++v ) {
					CHECK( send( channel_under_test, v ) ==
					       code( channel_result::done ) );
				}
				basically_channel_release_sender( channel_under_test );
			} ) );
		}
		basically_channel_release_sender( channel_under_test );
		for( auto *t : tasks ) {
			join( t );
		}
		CHECK( total == workers * each * ( each + 1 ) / 2 );
		CHECK( release_receiver( channel_under_test ).empty( ) );
	}

	// Slots as large and as aligned as an inline value can be
	void channel_large_slots( ) {
		struct alignas( 16 ) large {
			unsigned char bytes[256];
		};
		auto *const c =
		  basically_channel_new( 3, sizeof( large ), alignof( large ) );
		CHECK( c );
		for( int round = 0; round < 4; ++round ) {
			auto in = large{ };
			std::memset( in.bytes, round + 1, sizeof( in.bytes ) );
			CHECK( basically_channel_send( c, &in, nullptr, 0 ) ==
			       code( channel_result::done ) );
			auto out = large{ };
			CHECK( basically_channel_receive( c, &out, nullptr, 0 ) ==
			       code( channel_result::done ) );
			CHECK( std::memcmp( in.bytes, out.bytes, sizeof( in.bytes ) ) == 0 );
		}
		basically_channel_release_sender( c );
		(void)release_receiver( c );
		CHECK( not basically_channel_new(
		  std::numeric_limits<std::int64_t>::max( ) / 2, 8, 8 ) );
		CHECK( not basically_channel_new( 0, 8, 8 ) );
	}

	// Main waits for a consumer while it still holds the Sender
	void channel_consumer_blocked( ) {
		channel_under_test = new_channel( 1 );
		join( start_task( [] {
			auto value = std::int64_t{ };
			(void)receive( channel_under_test, value );
		} ) );
	}

	// Nothing receives from a full channel
	void channel_sender_blocked( ) {
		channel_under_test = new_channel( 1 );
		(void)send( channel_under_test, 1 );
		(void)send( channel_under_test, 2 );
	}

	// Two tasks that each receive from the other before they send
	void channels_crossed_blocked( ) {
		channel_under_test = new_channel( 1 );
		other_channel = new_channel( 1 );
		auto *const first = start_task( [] {
			auto value = std::int64_t{ };
			(void)receive( channel_under_test, value );
			(void)send( other_channel, value );
		} );
		auto *const second = start_task( [] {
			auto value = std::int64_t{ };
			(void)receive( other_channel, value );
			(void)send( channel_under_test, value );
		} );
		join( first );
		join( second );
	}

	// The one that was woken for a value or a slot can be cancelled before it
	// looks, and the next has to be woken for it

	std::atomic<bool> second_done{ false };

	std::size_t channel_waiting_count( channel *c, wait_kind kind ) {
		auto const lock = std::lock_guard( c->mutex );
		return kind == wait_kind::send ? c->waiting_senders.load( std::memory_order_relaxed )
		                               : c->waiting_receivers.load( std::memory_order_relaxed );
	}

	// Starts first, then second when first waits, so that first is woken first.
	// Then does what gives them something to do, and cancels first, before
	// either can look
	template<typename GiveWork>
	void cancel_the_woken( body_function first, body_function second,
	                       void *first_token, wait_kind kind,
	                       GiveWork give_work ) {
		auto *const c = static_cast<channel *>( channel_under_test );
		auto *const a = start_task( first );
		while( channel_waiting_count( c, kind ) < 1 ) {
			std::this_thread::yield( );
		}
		auto *const b = start_task( second );
		while( channel_waiting_count( c, kind ) < 2 ) {
			std::this_thread::yield( );
		}
		{
			auto const lock = std::lock_guard( c->mutex );
			static_cast<token *>( first_token )
			  ->cancelled_at.store( 0, std::memory_order_release );
			give_work( c );
		}
		// join would run it here, and a lost wake up has to fail, not hang
		auto const until = time_after( 100 * short_time );
		while( not second_done and now( ) < until ) {
			std::this_thread::yield( );
		}
		CHECK( second_done );
		// If the OS woke second first, first is still asleep and needs a wake
		// for its already-cancelled token
		basically_token_cancel_at( first_token, 0 );
		join( a );
		join( b );
	}

	void *first_token = nullptr;

	void channel_woken_receiver_cancelled( ) {
		// Both receivers have to wait at once, which needs two threads
		if( basically_task_threads( ) < 2 ) {
			return;
		}
		channel_under_test = new_channel( 1 );
		first_token = basically_token_new( nullptr );
		cancel_the_woken(
		  [] {
			  auto value = std::int64_t{ };
			  CHECK( receive( channel_under_test, value, never, first_token ) ==
			         code( channel_result::cancelled ) );
		  },
		  [] {
			  auto value = std::int64_t{ };
			  CHECK( receive( channel_under_test, value ) ==
			         code( channel_result::done ) );
			  CHECK( value == 5 );
			  second_done = true;
		  },
		  first_token, wait_kind::receive,
		  []( channel *c ) {
			  auto const value = std::int64_t{ 5 };
			  CHECK( c->try_enqueue( &value ) == channel::enqueue_status::ok );
			  c->recv_cv.notify_one( );
		  } );
		basically_token_release( first_token );
		basically_channel_release_sender( channel_under_test );
		CHECK( release_receiver( channel_under_test ).empty( ) );
	}

	void channel_woken_sender_cancelled( ) {
		if( basically_task_threads( ) < 2 ) {
			return;
		}
		channel_under_test = new_channel( 1 );
		first_token = basically_token_new( nullptr );
		CHECK( send( channel_under_test, 1 ) == code( channel_result::done ) );
		cancel_the_woken(
		  [] {
			  CHECK( send( channel_under_test, 2, never, first_token ) ==
			         code( channel_result::cancelled ) );
		  },
		  [] {
			  CHECK( send( channel_under_test, 3 ) == code( channel_result::done ) );
			  second_done = true;
		  },
		  first_token, wait_kind::send,
		  []( channel *c ) {
			  auto value = std::int64_t{ };
			  CHECK( c->try_dequeue( &value ) );
			  c->send_cv.notify_one( );
		  } );
		basically_token_release( first_token );
		basically_channel_release_sender( channel_under_test );
		CHECK( release_receiver( channel_under_test ) ==
		       std::vector<std::int64_t>{ 3 } );
	}

	// A position is claimed before its value is copied, so a later one can be
	// ready first.  Those that wait have to sleep until the oldest is, and then
	// all of them that can go on have to be woken

	std::atomic<int> finished{ 0 };

	// The processor time the program uses while this thread sleeps
	std::int64_t busy_time_while_asleep( ) {
		auto const before = std::clock( );
		std::this_thread::sleep_for( std::chrono::milliseconds( 200 ) );
		return static_cast<std::int64_t>( std::clock( ) - before ) * 1000 /
		       CLOCKS_PER_SEC;
	}

	bool both_finish( ) {
		auto const until = time_after( 100 * short_time );
		while( finished < 2 and now( ) < until ) {
			std::this_thread::yield( );
		}
		return finished == 2;
	}

	void channel_unpublished_value( ) {
		if( basically_task_threads( ) < 2 ) {
			return;
		}
		channel_under_test = new_channel( 4 );
		auto *const c = static_cast<channel *>( channel_under_test );
		auto const receive_one = [] {
			auto value = std::int64_t{ };
			CHECK( receive( channel_under_test, value ) ==
			       code( channel_result::done ) );
			++finished;
		};
		auto *const a = start_task( receive_one );
		auto *const b = start_task( receive_one );
		while( channel_waiting_count( c, wait_kind::receive ) < 2 ) {
			std::this_thread::yield( );
		}
		// The first Sender claims a position, the second sends a whole value
		c->enqueue_pos.fetch_add( 1 );
		CHECK( send( channel_under_test, 2 ) == code( channel_result::done ) );
		CHECK( busy_time_while_asleep( ) < 50 );
		// and now the first has copied its value
		auto const value = std::int64_t{ 1 };
		std::memcpy( c->slot_at( 0 ), &value, c->size );
		c->seqs[0].store( 1 );
		c->wake_one_receiver( );
		CHECK( both_finish( ) );
		join( a );
		join( b );
		basically_channel_release_sender( channel_under_test );
		CHECK( release_receiver( channel_under_test ).empty( ) );
	}

	void channel_unfreed_slot( ) {
		if( basically_task_threads( ) < 2 ) {
			return;
		}
		channel_under_test = new_channel( 2 );
		auto *const c = static_cast<channel *>( channel_under_test );
		CHECK( send( channel_under_test, 1 ) == code( channel_result::done ) );
		CHECK( send( channel_under_test, 2 ) == code( channel_result::done ) );
		auto const send_one = [] {
			CHECK( send( channel_under_test, 3 ) == code( channel_result::done ) );
			++finished;
		};
		auto *const a = start_task( send_one );
		auto *const b = start_task( send_one );
		while( channel_waiting_count( c, wait_kind::send ) < 2 ) {
			std::this_thread::yield( );
		}
		// The first Receiver claims a value, the second receives a whole one
		c->dequeue_pos.fetch_add( 1 );
		auto value = std::int64_t{ };
		CHECK( receive( channel_under_test, value ) ==
		       code( channel_result::done ) );
		CHECK( value == 2 );
		CHECK( busy_time_while_asleep( ) < 50 );
		// and now the first has copied its value out
		c->seqs[0].store( 4 );
		c->wake_one_sender( );
		CHECK( both_finish( ) );
		join( a );
		join( b );
		basically_channel_release_sender( channel_under_test );
		CHECK( release_receiver( channel_under_test ) ==
		       std::vector<std::int64_t>{ 3, 3 } );
	}

	// Two Receivers released at once, with no Sender left, free the channel
	// once.  A leak or a second free is for the sanitizers to see
	void channel_receivers_released( ) {
		for( int n = 0; n < 2000; ++n ) {
			channel_under_test = new_channel( 1 );
			basically_channel_retain_receiver( channel_under_test );
			basically_channel_release_sender( channel_under_test );
			auto *const other = start_task( [] {
				(void)release_receiver( channel_under_test );
			} );
			(void)release_receiver( channel_under_test );
			join( other );
		}
	}

	struct test_case {
		std::string_view name;
		void ( *run )( );
		bool is_deadlock;
	};

	constexpr test_case cases[] = {
	  { "main_alone", main_alone, true },
	  { "task_blocked", task_blocked, true },
	  { "many_blocked", many_blocked, true },
	  { "detached_blocked", detached_blocked, true },
	  { "queued_task_wakes", queued_task_wakes, false },
	  { "queued_task_counts", queued_task_counts, false },
	  { "time_limit", time_limit, false },
	  { "token_deadline", token_deadline, false },
	  { "cancelled_from_outside", cancelled_from_outside, false },
	  { "drop_cancels_wait", drop_cancels_wait, false },
	  { "inline_task_token", inline_task_token, false },
	  { "channel_order", channel_order, false },
	  { "channel_no_receivers", channel_no_receivers, false },
	  { "channel_copied_senders", channel_copied_senders, false },
	  { "channel_time_limits", channel_time_limits, false },
	  { "channel_cancelled", channel_cancelled, false },
	  { "channel_drop_cancels", channel_drop_cancels, false },
	  { "channel_many", channel_many, false },
	  { "channel_large_slots", channel_large_slots, false },
	  { "channel_woken_receiver_cancelled", channel_woken_receiver_cancelled,
	    false },
	  { "channel_woken_sender_cancelled", channel_woken_sender_cancelled,
	    false },
	  { "channel_unpublished_value", channel_unpublished_value, false },
	  { "channel_unfreed_slot", channel_unfreed_slot, false },
	  { "channel_receivers_released", channel_receivers_released, false },
	  { "channel_consumer_blocked", channel_consumer_blocked, true },
	  { "channel_sender_blocked", channel_sender_blocked, true },
	  { "channels_crossed_blocked", channels_crossed_blocked, true } };
} // namespace

int main( int argc, char **argv ) {
	auto const name = std::string_view( argc > 1 ? argv[1] : "" );
	for( auto const &c : cases ) {
		if( c.name != name ) {
			continue;
		}
		if( c.is_deadlock ) {
			// The runtime aborts after its report, which is what CTest looks for
			(void)std::signal( SIGABRT, []( int ) {
				std::_Exit( 0 );
			} );
		}
		basically_deadlocks_detect( );
		c.run( );
		if( c.is_deadlock ) {
			(void)std::fputs( "failed: no deadlock was reported\n", stderr );
			return 1;
		}
		(void)std::puts( "ok" );
		return 0;
	}
	(void)std::fputs( "failed: no such case\n", stderr );
	return 1;
}
