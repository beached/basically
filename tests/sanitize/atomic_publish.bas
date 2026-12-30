' EXPECT: exit 0
' FLAGS: --allow-reserved
' OUTPUT: 42
' A store that releases and a load that acquires order what was written before
' the store with what is read after the load, so ThreadSanitizer has nothing to
' report
import std.task

unsafe function Read( data as Int64, ready as Int64 ) as Int64
	var flag = 0
	repeat
		flag = __AtomicLoadAt( Int64, std.sys.to_handle( ready ), __LoadOrder.acquire )
	until flag <> 0
	var value as Int64[]
	std.copy_from_handle( std.sys.to_handle( data ), 1, value )
	return value[0]
endfunction

unsafe function Main( ) as Int32
	var shared = { 0, 0 } as Int64[]
	var data = std.sys.address( shared )
	var ready = data + 8
	var reader = std.task.run( function( ) Read( data, ready ) )
	var value = { 42 } as Int64[]
	std.copy_to_handle( value, std.sys.to_handle( data ) )
	__AtomicStoreAt( std.sys.to_handle( ready ), 1, __StoreOrder.release )
	std.io.println( std.task.wait( reader ) )
	return 0
endfunction
