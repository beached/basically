' EXPECT: exit 0
' NATIVE ONLY
' OUTPUT: socket ping pong
' OUTPUT: file true saved
' OUTPUT: refused true true true
' OUTPUT: not inherited true
' Descriptors from elsewhere, here from C
import std.process

declare function socketpair lib "c" ( domain as Int32, type as Int32, protocol as Int32, ends as Int32[] mutable ) as Int32

declare function creat lib "c" ( path as std.CString, mode as UInt32 ) as Int32

unsafe function Refused( fd as Int32 ) as Boolean
	try
		_ = std.process.adopt_reader( fd )
	catch( _ as std.process.ProcessError )
		return true
	endtry
	return false
endfunction

unsafe function Main( ) as Int32
	' AF_UNIX and SOCK_STREAM.  Both ends read and write
	var ends = Int32[2]
	std.ensure( socketpair( 1 as Int32, 1 as Int32, 0 as Int32, ends ) = 0 as Int32, "sockets" )
	var reader = std.process.adopt_reader( ends[0] )
	var writer = std.process.adopt_writer( ends[1] )
	writer.write_line( "ping" )
	var ping = reader.read_line( )
	writer.write( "pong" )
	writer.close( )
	std.io.println( "socket {} {}", ping, reader.read_text( ) )

	var fd = creat( "process_adopt.tmp", 420 as UInt32 )
	var wrong = Refused( fd )
	var saved = std.process.adopt_writer( fd )
	saved.write( "saved" )
	saved.close( )
	std.io.println( "file {} {}", wrong, std.io.read_text( "process_adopt.tmp" ) )

	var write_only = creat( "process_adopt.tmp", 420 as UInt32 )
	std.io.println( "refused {} {} {}", Refused( -1 as Int32 ), Refused( 900 as Int32 ), Refused( write_only ) )

	fd = creat( "process_adopt.tmp", 420 as UInt32 )
	var held = std.process.adopt_writer( fd )
	var listed = std.process.run( "sh", { "-c", "test -e /proc/self/fd/$0", fd as String } )
	std.io.println( "not inherited {}", not listed.success( ) )
	held.close( )
	std.io.delete_file( "process_adopt.tmp" )
	return 0
endfunction
