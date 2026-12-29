// Signals, for std.signal.
//
// The handler only records that a signal arrived, and writes to a pipe.  A
// thread, the dispatcher, reads the pipe and gives the notification to each
// subscription.  All that the handler uses lasts as long as the process, as a
// handler can still be running when its signal is unsubscribed.

#include "basically_tasks.h"

#include <cstdint>

#if not defined( _WIN32 )
#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <limits>
#include <mutex>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <vector>
#endif

#define BASICALLY_EXPORT extern "C" __attribute__( ( visibility( "default" ) ) )

namespace {
	// std.signal uses the same numbers
	enum class subscribe_status : std::int32_t { ok = 0, conflict = 1, failed = 2 };
	constexpr std::int64_t timed_out = -1;
	constexpr std::int64_t cancelled = -2;
} // namespace

#if not defined( _WIN32 )
extern "C" void basically_token_retain( void *handle );
extern "C" void basically_token_release( void *handle );
extern "C" void basically_token_cancel_at( void *handle, std::int64_t time );
extern "C" bool basically_token_is_cancelled( void *handle );

namespace {
	// The members of std.signal.Signal, in order
	enum class signal_id : std::uint32_t {
		interrupt,
		terminate,
		hangup,
		quit,
		user1,
		user2,
		window_change,
		console_break
	};
	constexpr std::uint32_t signal_count = 8;
	// console_break has none
	constexpr auto native_numbers =
	  std::array<int, signal_count>{ SIGINT, SIGTERM, SIGHUP, SIGQUIT, SIGUSR1, SIGUSR2, SIGWINCH, 0 };

	constexpr std::uint32_t bit( std::uint32_t id ) {
		return std::uint32_t{ 1 } << id;
	}

	// std.signal.ShutdownPolicy, in order
	enum class shutdown_policy : std::int64_t { cooperative, terminate_on_interrupt, terminate_on_repeat };

	static_assert( std::atomic<std::uint32_t>::is_always_lock_free );
	static_assert( std::atomic<int>::is_always_lock_free );

	// What the handler uses
	constinit std::atomic<std::uint32_t> arrived{ 0 };
	constinit std::atomic<int> wake_pipe{ -1 };

	extern "C" void on_signal( int number ) {
		auto const saved_error = errno;
		for( std::uint32_t id = 0; id < signal_count; ++id ) {
			if( native_numbers[id] == number ) {
				arrived.fetch_or( bit( id ) );
				break;
			}
		}
		// A full pipe is already readable
		auto const wake = char{ 0 };
		while( ::write( wake_pipe.load( ), &wake, 1 ) < 0 and errno == EINTR ) {}
		errno = saved_error;
	}

	struct subscription {
		std::uint32_t const signals;
		bool const override_ignored;
		// Null for a watcher
		void *const token;
		shutdown_policy const policy;
		// What has arrived and not been taken
		std::atomic<std::uint32_t> pending{ 0 };
		// The first signal of a shutdown, or -1
		std::atomic<std::int64_t> reason{ -1 };
		// Where to look first for the next signal to take, so that each gets a
		// turn.  Only its one consumer uses it
		std::uint32_t next = 0;
	};

	struct disposition {
		std::uint32_t subscribers = 0;
		std::uint32_t overriding = 0;
		bool installed = false;
		// What it was before, while installed
		struct sigaction before {};
	};

	struct registry {
		std::mutex mutex{ };
		std::array<disposition, signal_count> dispositions{ };
		std::vector<subscription *> subscriptions{ };
		bool dispatching = false;
	};

	// Never destroyed, as the dispatcher can still use it while the program exits
	registry &the_registry( ) {
		static auto *const result = new registry( );
		return *result;
	}

	[[noreturn]] void broken( ) {
		std::abort( );
	}

	// With the mutex locked
	void restore( std::uint32_t id, disposition &d ) {
		if( d.installed ) {
			if( ::sigaction( native_numbers[id], &d.before, nullptr ) != 0 ) {
				broken( );
			}
			d.installed = false;
			arrived.fetch_and( ~bit( id ) );
		}
	}

	// Installs or restores, to match who subscribes.  With the mutex locked
	subscribe_status update( std::uint32_t id ) {
		auto &d = the_registry( ).dispositions[id];
		if( d.subscribers == 0 ) {
			restore( id, d );
			return subscribe_status::ok;
		}
		struct sigaction current {};
		if( d.installed ) {
			current = d.before;
		} else if( ::sigaction( native_numbers[id], nullptr, &current ) != 0 ) {
			return subscribe_status::failed;
		}
		bool const ignored = current.sa_handler == SIG_IGN;
		if( not ignored and current.sa_handler != SIG_DFL ) {
			// A handler of foreign code
			return d.installed ? subscribe_status::ok : subscribe_status::conflict;
		}
		if( ignored and d.overriding == 0 ) {
			restore( id, d );
			return subscribe_status::ok;
		}
		if( d.installed ) {
			return subscribe_status::ok;
		}
		struct sigaction handled {};
		handled.sa_handler = on_signal;
		sigemptyset( &handled.sa_mask );
		// So that reading and writing go on
		handled.sa_flags = SA_RESTART;
		d.before = current;
		if( ::sigaction( native_numbers[id], &handled, nullptr ) != 0 ) {
			return subscribe_status::failed;
		}
		d.installed = true;
		return subscribe_status::ok;
	}

	void dispatch( ) {
		auto &r = the_registry( );
		auto to_cancel = std::vector<void *>( );
		auto exit_status = 0;
		{
			auto const lock = std::lock_guard( r.mutex );
			auto const observed = arrived.exchange( 0 );
			for( auto *s : r.subscriptions ) {
				auto const mine = observed & s->signals;
				if( mine == 0 ) {
					continue;
				}
				if( not s->token ) {
					s->pending.fetch_or( mine );
					continue;
				}
				for( std::uint32_t id = 0; id < signal_count; ++id ) {
					if( ( mine & bit( id ) ) == 0 ) {
						continue;
					}
					if( s->reason.load( ) < 0 ) {
						s->reason.store( id );
						basically_token_retain( s->token );
						to_cancel.push_back( s->token );
						continue;
					}
					bool const is_interrupt = id == static_cast<std::uint32_t>( signal_id::interrupt ) or
					                          id == static_cast<std::uint32_t>( signal_id::console_break );
					if( s->policy == shutdown_policy::terminate_on_repeat or
					    ( s->policy == shutdown_policy::terminate_on_interrupt and is_interrupt ) ) {
						exit_status = 128 + native_numbers[id];
					}
				}
			}
		}
		for( auto *token : to_cancel ) {
			basically_token_cancel_at( token, 0 );
			basically_token_release( token );
		}
		if( exit_status != 0 ) {
			::_exit( exit_status );
		}
		basically_runtime::wake_waiters( );
	}

	// With the mutex locked.  Once made, the pipe and the thread stay
	bool start_dispatcher( ) {
		auto &r = the_registry( );
		if( r.dispatching ) {
			return true;
		}
		int ends[2];
		if( ::pipe( ends ) != 0 ) {
			return false;
		}
		auto const close_both = [&] {
			::close( ends[0] );
			::close( ends[1] );
		};
		if( ::fcntl( ends[0], F_SETFD, FD_CLOEXEC ) != 0 or ::fcntl( ends[1], F_SETFD, FD_CLOEXEC ) != 0 or
		    ::fcntl( ends[1], F_SETFL, O_NONBLOCK ) != 0 ) {
			close_both( );
			return false;
		}
		try {
			std::thread( [read_end = ends[0]] {
				char buffer[64];
				while( true ) {
					auto const count = ::read( read_end, buffer, sizeof( buffer ) );
					if( count > 0 ) {
						dispatch( );
					} else if( count == 0 or errno != EINTR ) {
						broken( );
					}
				}
			} ).detach( );
		} catch( std::system_error const & ) {
			close_both( );
			return false;
		}
		wake_pipe.store( ends[1] );
		r.dispatching = true;
		return true;
	}

	// With the mutex locked
	void remove( subscription const &s, std::uint32_t signals ) {
		for( std::uint32_t id = 0; id < signal_count; ++id ) {
			if( ( signals & bit( id ) ) != 0 ) {
				auto &d = the_registry( ).dispositions[id];
				--d.subscribers;
				d.overriding -= s.override_ignored ? 1U : 0U;
				(void)update( id );
			}
		}
	}

	// Takes one signal that is pending, or gives -1
	std::int64_t take_pending( subscription &s ) {
		auto const pending = s.pending.load( );
		for( std::uint32_t n = 0; n < signal_count; ++n ) {
			auto const id = ( s.next + n ) % signal_count;
			if( ( pending & bit( id ) ) != 0 ) {
				s.pending.fetch_and( ~bit( id ) );
				s.next = id + 1;
				return id;
			}
		}
		return timed_out;
	}
} // namespace

// Subscribes to the signals, a bit for each.  A shutdown gives the token that
// the first one cancels, and a watcher gives null.  status is why the result is
// null, and failed_signal which signal that was
BASICALLY_EXPORT void *basically_signal_subscribe( std::int64_t signals, bool override_ignored, void *token,
                                                   std::int64_t policy, std::int64_t *status,
                                                   std::int64_t *failed_signal ) {
	auto &r = the_registry( );
	auto const lock = std::lock_guard( r.mutex );
	auto const fail = [&]( subscribe_status why, std::uint32_t id ) -> void * {
		*status = static_cast<std::int64_t>( why );
		*failed_signal = id;
		return nullptr;
	};
	if( not start_dispatcher( ) ) {
		return fail( subscribe_status::failed, 0 );
	}
	auto *const result = new subscription{ static_cast<std::uint32_t>( signals ), override_ignored, token,
	                                       static_cast<shutdown_policy>( policy ) };
	auto added = std::uint32_t{ 0 };
	for( std::uint32_t id = 0; id < signal_count; ++id ) {
		if( ( result->signals & bit( id ) ) == 0 or native_numbers[id] == 0 ) {
			continue;
		}
		auto &d = r.dispositions[id];
		++d.subscribers;
		d.overriding += override_ignored ? 1U : 0U;
		added |= bit( id );
		if( auto const why = update( id ); why != subscribe_status::ok ) {
			remove( *result, added );
			delete result;
			return fail( why, id );
		}
	}
	if( token ) {
		basically_token_retain( token );
		basically_runtime::cancelled_externally( token );
	}
	r.subscriptions.push_back( result );
	*status = static_cast<std::int64_t>( subscribe_status::ok );
	return result;
}

BASICALLY_EXPORT void basically_signal_unsubscribe( void *handle ) {
	auto *const s = static_cast<subscription *>( handle );
	auto &r = the_registry( );
	{
		auto const lock = std::lock_guard( r.mutex );
		std::erase( r.subscriptions, s );
		remove( *s, s->signals );
	}
	if( s->token ) {
		basically_token_release( s->token );
	}
	delete s;
}

// Takes a signal, waiting until a time for one.  Gives its number, timed_out,
// or cancelled, which counts before a signal that is pending
BASICALLY_EXPORT std::int64_t basically_signal_wait( void *handle, void *token, std::int64_t time ) {
	auto *const s = static_cast<subscription *>( handle );
	auto const has_pending = []( void *context ) {
		return static_cast<subscription *>( context )->pending.load( ) != 0;
	};
	basically_runtime::wait_for_event( token, time, has_pending, s );
	if( token and basically_token_is_cancelled( token ) ) {
		return cancelled;
	}
	return take_pending( *s );
}

BASICALLY_EXPORT std::int64_t basically_signal_reason( void *handle ) {
	return static_cast<subscription *>( handle )->reason.load( );
}

// Sends the signal to this process.  Gives whether it could
BASICALLY_EXPORT bool basically_signal_send_self( std::int64_t signal ) {
	auto const number = native_numbers[static_cast<std::size_t>( signal )];
	return number != 0 and ::kill( ::getpid( ), number ) == 0;
}
#else
// There is no Windows console backend yet, so subscribing fails
BASICALLY_EXPORT void *basically_signal_subscribe( std::int64_t, bool, void *, std::int64_t, std::int64_t *status,
                                                   std::int64_t *failed_signal ) {
	*status = static_cast<std::int64_t>( subscribe_status::failed );
	*failed_signal = 0;
	return nullptr;
}

BASICALLY_EXPORT void basically_signal_unsubscribe( void * ) {}

BASICALLY_EXPORT std::int64_t basically_signal_wait( void *, void *, std::int64_t ) {
	return timed_out;
}

BASICALLY_EXPORT std::int64_t basically_signal_reason( void * ) {
	return timed_out;
}

BASICALLY_EXPORT bool basically_signal_send_self( std::int64_t ) {
	return false;
}
#endif
