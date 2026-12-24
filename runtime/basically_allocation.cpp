// The default heap alignment comes from the target C++ runtime.

#include <cstddef>
#include <cstdint>

extern "C" __attribute__( ( visibility( "default" ) ) )
std::uint64_t basically_malloc_alignment( ) {
	return alignof( std::max_align_t );
}
