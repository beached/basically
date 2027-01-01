' EXPECT: exit 0
' NATIVE ONLY
' FLAGS: --allow-reserved
' OUTPUT: flags true true
' OUTPUT: timed out true
' OUTPUT: token true
' OUTPUT: token time true
' OUTPUT: task cancelled true
' OUTPUT: transferred 8000000 true
' OUTPUT: end true
' OUTPUT: no reader true
' OUTPUT: signal not pending true
' The wait for descriptors, and reading and writing pipes with it
import std.task
import std.task_runtime
import std.time

declare function get_flags lib "c" alias "fcntl" ( fd as Int32, command as Int32, argument as Int32 ) as Int32

class Ends
	var reader = 0 as Int32
	var writer = 0 as Int32
endclass

' A pipe whose ends do not block
unsafe function Open( ) as Ends
	var ends = Ends( )
	std.ensure( __OpenPipe( ends.reader, ends.writer ) = 0 as Int32, "a pipe" )
	std.ensure( __SetNonblocking( ends.reader ) and __SetNonblocking( ends.writer ), "nonblocking" )
	return ends
endfunction

unsafe function Close( fd as Int32 )
	_ = std.platform.posix.close( fd )
endfunction

' Reads one byte, and gives the status
unsafe function ReadOne( fd as Int32, token as std.task.Token, time as Int64 ) as Int64
	var bytes = Byte[1]
	var count = 0
	var code = 0 as Int32
	return __ReadDescriptor( fd, std.sys.handle_to( bytes ), 1, token.__State( ), time, count, code )
endfunction

unsafe function ReadAll( fd as Int32 ) as Int64
	var bytes = Byte[65536]
	var total = 0
	var count = 0
	var code = 0 as Int32
	while true
		var status = __ReadDescriptor( fd, std.sys.handle_to( bytes ), bytes.size( ), __AddressHandle( 0 ), __Never, count, code )
		std.ensure( status = __DescriptorReady, "a read" )
		if count = 0 then
			return total
		endif
		total = total + count
	wend
endfunction

unsafe function Main( ) as Int32
	var ends = Open( )
	' F_GETFD gives FD_CLOEXEC
	std.io.println( "flags {} {}", get_flags( ends.reader, 1 as Int32, 0 as Int32 ) = 1 as Int32, get_flags( ends.writer, 1 as Int32, 0 as Int32 ) = 1 as Int32 )

	var none = std.task.Token( )
	var status = ReadOne( ends.reader, none, __TimeAfter( 20000000 ) )
	std.io.println( "timed out {}", status = __DescriptorTimedOut )

	var stop = std.task.Token( )
	var reader = ends.reader
	var blocked = std.task.run( function( ) ReadOne( reader, stop, __Never ) )
	std.time.sleep( std.time.milliseconds( 20 ) )
	stop.cancel( )
	std.io.println( "token {}", std.task.wait( blocked ) = __DescriptorCancelled )

	var limited = none.child( std.time.milliseconds( 20 ) )
	std.io.println( "token time {}", ReadOne( ends.reader, limited, __Never ) = __DescriptorCancelled )

	' The read is not passed a token, and watches its task's
	var task = std.task.run( function( ) ReadOne( reader, none, __Never ) )
	std.time.sleep( std.time.milliseconds( 20 ) )
	std.task.cancel( task )
	std.io.println( "task cancelled {}", std.task.wait( task ) = __DescriptorCancelled )

	' Far more than a pipe holds, so both sides wait many times
	var total = std.task.run( function( ) ReadAll( reader ) )
	var large = Byte[8000000]
	var count = 0
	var code = 0 as Int32
	var wrote = __WriteDescriptor( ends.writer, std.sys.handle_to( large ), large.size( ), __AddressHandle( 0 ), __Never, count, code )
	Close( ends.writer )
	var read = std.task.wait( total )
	std.io.println( "transferred {} {}", read, wrote = __DescriptorReady and count = large.size( ) )
	std.io.println( "end {}", ReadOne( ends.reader, none, __Never ) = __DescriptorReady )
	Close( ends.reader )

	var broken = Open( )
	Close( broken.reader )
	wrote = __WriteDescriptor( broken.writer, std.sys.handle_to( large ), 10, __AddressHandle( 0 ), __Never, count, code )
	' EPIPE, and the program goes on
	std.io.println( "no reader {}", wrote = __DescriptorFailed and code = 32 as Int32 )
	var pending_memory as Int64[const 16]
	var pending = std.sys.handle_to( pending_memory )
	_ = std.platform.posix.sigpending( pending )
	std.io.println( "signal not pending {}", std.platform.posix.sigismember( pending, 13 as Int32 ) = 0 as Int32 )
	Close( broken.writer )
	return 0
endfunction
