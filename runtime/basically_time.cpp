// The clocks of std.time.  In a file of its own so that a program that only
// times something is not linked with what tasks need

#include <chrono>
#include <cstdint>

#define BASICALLY_EXPORT extern "C" __attribute__( ( visibility( "default" ) ) )

// Nanoseconds of a clock that never goes back
BASICALLY_EXPORT std::int64_t basically_time_now( ) {
	return std::chrono::duration_cast<std::chrono::nanoseconds>( std::chrono::steady_clock::now( ).time_since_epoch( ) )
	  .count( );
}

// Nanoseconds since 1970 of the clock that tells the date, in UTC
BASICALLY_EXPORT std::int64_t basically_system_time_now( ) {
	return std::chrono::duration_cast<std::chrono::nanoseconds>( std::chrono::system_clock::now( ).time_since_epoch( ) )
	  .count( );
}
