// The leap seconds that std.time's UtcClock counts.  In a file of its own so
// that only programs that use them are linked with it

#include <algorithm>
#include <cstdint>
#include <vector>

#if defined( _WIN32 )
#include <chrono>
#else
#include <cstdio>
#include <cstdlib>
#include <string>
#endif

#define BASICALLY_EXPORT extern "C" __attribute__( ( visibility( "default" ) ) )

namespace {
	struct LeapSecond {
		// Since 1970 without leap seconds.  The leap second is just before this
		std::int64_t time;
		// 1, or -1 for a second that is left out, which has never been
		std::int64_t value;
	};

	// Those announced when this was written
	constexpr std::int64_t known[] = {
	  78796800,   94694400,   126230400, 157766400, 189302400,  220924800,
	  252460800,  283996800,  315532800, 362793600, 394329600,  425865600,
	  489024000,  567993600,  631152000, 662688000, 709948800,  741484800,
	  773020800,  820454400,  867715200, 915148800, 1136073600, 1230768000,
	  1341100800, 1435708800, 1483228800 };

	// Adds those of the system's that are later than the ones known here
	void add_later( std::vector<LeapSecond> &result ) {
#if defined( _WIN32 )
		for( auto const &leap : std::chrono::get_tzdb( ).leap_seconds ) {
			auto const time =
			  static_cast<std::int64_t>( leap.date( ).time_since_epoch( ).count( ) );
			if( time > result.back( ).time ) {
				result.push_back( { time, leap.value( ).count( ) } );
			}
		}
#else
		auto const *const chosen = std::getenv( "TZDIR" );
		for( auto const *directory : { chosen,
		                               "/usr/share/zoneinfo",
		                               "/usr/lib/zoneinfo",
		                               "/usr/share/lib/zoneinfo" } ) {
			auto *const file =
			  directory
			    ? std::fopen(
			        ( std::string( directory ) + "/leap-seconds.list" ).c_str( ),
			        "r" )
			    : nullptr;
			if( not file ) {
				continue;
			}
			// Each line has seconds since 1900, and how far TAI is ahead from then on
			constexpr long long from_1900_to_1970 = 2208988800;
			auto ahead = 0LL;
			char line[256];
			while( std::fgets( line, sizeof( line ), file ) ) {
				auto time = 0LL;
				auto now_ahead = 0LL;
				if( std::sscanf( line, "%lld %lld", &time, &now_ahead ) != 2 ) {
					continue;
				}
				time -= from_1900_to_1970;
				auto const value = now_ahead - ahead;
				ahead = now_ahead;
				if( time > result.back( ).time and ( value == 1 or value == -1 ) ) {
					result.push_back( { time, value } );
				}
			}
			std::fclose( file );
			return;
		}
#endif
	}

	std::vector<LeapSecond> const &leap_seconds( ) {
		// Never destroyed, as other threads can still use it when Main ends
		static auto const &result = *[] {
			auto *const leaps = new std::vector<LeapSecond>{ };
			for( auto const time : known ) {
				leaps->push_back( { time, 1 } );
			}
			try {
				add_later( *leaps );
			} catch( ... ) {}
			return leaps;
		}( );
		return result;
	}
} // namespace

// How many leap seconds there were at a time that does not count them
BASICALLY_EXPORT std::int64_t basically_leap_seconds_at( std::int64_t time ) {
	auto result = std::int64_t{ 0 };
	for( auto const &leap : leap_seconds( ) ) {
		if( time < leap.time ) {
			break;
		}
		result += leap.value;
	}
	return result;
}

// The same for a time that counts them.  is_leap is 1 during a leap second,
// which is then one of them, and otherwise 0
BASICALLY_EXPORT std::int64_t
basically_leap_seconds_of_utc( std::int64_t time, std::int64_t *is_leap ) {
	auto result = std::int64_t{ 0 };
	*is_leap = 0;
	for( auto const &leap : leap_seconds( ) ) {
		auto const start =
		  leap.time + result + std::min<std::int64_t>( leap.value, 0 );
		if( time < start ) {
			break;
		}
		result += leap.value;
		*is_leap = leap.value > 0 and time == start ? 1 : 0;
	}
	return result;
}

// The leap second at an index: what it adds, or 0 past the last
BASICALLY_EXPORT std::int64_t basically_leap_second_at( std::int64_t index,
                                                        std::int64_t *time ) {
	auto const &leaps = leap_seconds( );
	if( index < 0 or index >= static_cast<std::int64_t>( leaps.size( ) ) ) {
		return 0;
	}
	*time = leaps[static_cast<std::size_t>( index )].time;
	return leaps[static_cast<std::size_t>( index )].value;
}
