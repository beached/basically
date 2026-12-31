' EXPECT: exit 66
' FLAGS: --allow-reserved
' MESSAGE: ThreadSanitizer: data race
' Main and a task write the same memory, with nothing to order them.  They meet
' first, so that both are running, with relaxed atomics, which order nothing.
' Anything that did, such as a channel, could by chance order the writes too.
' Main then writes later, as ThreadSanitizer can miss two writes that happen at
' the same moment
import std.task

declare function usleep lib "c" ( microseconds as UInt32 ) as Int32

unsafe function Write( address as Int64, arrived as Int64, delay as Int64 ) as Int64
	var value = { 1 } as Int64[]
	var count = std.sys.to_handle( arrived )
	_ = __AtomicFetchAddAt( count, 1, __MemoryOrder.relaxed )
	while __AtomicLoadAt( Int64, count, __LoadOrder.relaxed ) < 2
	wend
	_ = usleep( delay as UInt32 )
	std.copy_to_handle( value, std.sys.to_handle( address ) )
	return 0
endfunction

unsafe function Main( ) as Int32
	var shared = { 0 } as Int64[]
	var met = { 0 } as Int64[]
	var address = std.sys.address( shared )
	var arrived = std.sys.address( met )
	var other = std.task.run( function( ) Write( address, arrived, 0 ) )
	_ = Write( address, arrived, 10000 )
	_ = std.task.wait( other )
	std.io.println( shared[0] )
	return 0
endfunction
