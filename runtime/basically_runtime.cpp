// The runtime library of compiled programs.  Its functions are called by the
// prelude through FFI, so they have C names and C types

#include <charconv>
#include <cstdint>

#define BASICALLY_EXPORT extern "C" __attribute__( ( visibility( "default" ) ) )

namespace {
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
