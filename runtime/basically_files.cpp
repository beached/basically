// Memory mapped files, for the prelude's std.io.MappedFile.  In a file of its
// own so that only programs that use them are linked with it

#include <daw/daw_memory_mapped_file.h>

#include <cerrno>
#include <cstdint>
#include <new>
#include <sys/stat.h>

#define BASICALLY_EXPORT extern "C" __attribute__( ( visibility( "default" ) ) )

using mapped_file = daw::filesystem::memory_mapped_file_t<char>;

// Maps the whole of a file, to read.  Gives what to pass to
// basically_file_unmap, and where the bytes are and how many there are.  An
// empty file has none, and data is null.  When it fails the result is null,
// data and size are not changed, and errno has the reason
BASICALLY_EXPORT void *basically_file_map( char const *path, void const **data, std::int64_t *size ) {
	auto *const file = new( std::nothrow ) mapped_file{ };
	if( not file ) {
		errno = ENOMEM;
		return nullptr;
	}
	if( not file->open( path ) ) {
		auto reason = errno;
		delete file;
		// Some file systems give a directory a size, and mapping that much fails
		// with a reason that does not say what is wrong
		struct stat info { };
		if( stat( path, &info ) == 0 and S_ISDIR( info.st_mode ) ) {
			reason = EISDIR;
		}
		errno = reason;
		return nullptr;
	}
	*data = file->data( );
	*size = static_cast<std::int64_t>( file->size( ) );
	return file;
}

BASICALLY_EXPORT void basically_file_unmap( void *file ) {
	delete static_cast<mapped_file *>( file );
}
