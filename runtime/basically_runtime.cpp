// The runtime library of compiled programs.  Its functions are called by the
// prelude through FFI, so they have C names and C types

#include <charconv>
#include <cmath>
#include <cstdint>

#define BASICALLY_EXPORT extern "C" __attribute__( ( visibility( "default" ) ) )

namespace {
	template<typename Float>
	std::int64_t to_chars( Float value, char *units, std::int64_t capacity ) {
		if( capacity < 0 ) {
			return -1;
		}
		// The sign of a NaN means nothing, and 0.0 / 0.0 sets it on x86
		if( std::isnan( value ) ) {
			value = std::abs( value );
		}
		auto const result = std::to_chars( units, units + capacity, value );
		if( result.ec != std::errc{ } ) {
			return -1;
		}
		return result.ptr - units;
	}
} // namespace

// Writes the shortest text that reads back as value, such as 0.1, 2, 1e+16,
// inf, -inf or nan (never -nan), without using the locale.  Gives the number of units written,
// or -1 when capacity is too small.  32 units are always enough
BASICALLY_EXPORT std::int64_t basically_float64_to_chars( double value, char *units,
                                                          std::int64_t capacity ) {
	return to_chars( value, units, capacity );
}

BASICALLY_EXPORT std::int64_t basically_float32_to_chars( float value, char *units,
                                                          std::int64_t capacity ) {
	return to_chars( value, units, capacity );
}
