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

	template<typename Float>
	std::int64_t to_chars_precise( Float value, char *units, std::int64_t capacity, std::int64_t precision,
	                               bool scientific ) {
		if( capacity < 0 ) {
			return -1;
		}
		if( std::isnan( value ) ) {
			value = std::abs( value );
		}
		auto const format = scientific ? std::chars_format::scientific : std::chars_format::fixed;
		auto const result = precision < 0 ? std::to_chars( units, units + capacity, value, format )
		                                  : std::to_chars( units, units + capacity, value, format,
		                                                   static_cast<int>( precision ) );
		if( result.ec != std::errc{ } ) {
			return -1;
		}
		return result.ptr - units;
	}

	// status is 0 for a number, 1 when there is none and 2 when it does not fit.
	// These are the constants of std.numeric.ParseResult in the prelude
	template<typename Float>
	std::int64_t from_chars( char const *units, std::int64_t size, std::int64_t start, Float *value,
	                         std::int32_t *status ) {
		auto const *const first = units + start;
		auto parsed = Float{ };
		auto const result = std::from_chars( first, units + size, parsed );
		if( result.ec == std::errc::invalid_argument ) {
			*status = 1;
			return 0;
		}
		if( result.ec == std::errc::result_out_of_range ) {
			*status = 2;
		} else {
			*status = 0;
			*value = parsed;
		}
		return result.ptr - first;
	}
} // namespace

// Writes value with precision digits after the point, in fixed notation such as
// 3.14, or scientific such as 3.14e+00.  A negative precision is the shortest
// that reads back, which scientific allows.  Gives the number of units written,
// or -1 when capacity is too small.  Fixed needs up to 310 units more than the
// precision for a Float64
BASICALLY_EXPORT std::int64_t basically_float64_to_chars_precise( double value, char *units, std::int64_t capacity,
                                                                  std::int64_t precision, bool scientific ) {
	return to_chars_precise( value, units, capacity, precision, scientific );
}

BASICALLY_EXPORT std::int64_t basically_float32_to_chars_precise( float value, char *units, std::int64_t capacity,
                                                                  std::int64_t precision, bool scientific ) {
	return to_chars_precise( value, units, capacity, precision, scientific );
}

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

// Reads the longest number at units[start], before units[size], without using
// the locale.  Gives how many units it has, and changes value only when status
// is 0
BASICALLY_EXPORT std::int64_t basically_float64_from_chars( char const *units, std::int64_t size,
                                                            std::int64_t start, double *value,
                                                            std::int32_t *status ) {
	return from_chars( units, size, start, value, status );
}

BASICALLY_EXPORT std::int64_t basically_float32_from_chars( char const *units, std::int64_t size,
                                                            std::int64_t start, float *value,
                                                            std::int32_t *status ) {
	return from_chars( units, size, start, value, status );
}
