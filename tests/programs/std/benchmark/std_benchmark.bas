' EXPECT: exit 0
' OUTPUT: 5 durations, 10 calls, sum 70
' OUTPUT: 3 durations, 6 calls
' OUTPUT: 0 durations
' std.benchmark.run calls work as often to warm up as to time it, with the
' arguments given, whether or not it has a result
import std.benchmark
import std.time

class Counter
	var calls = 0
	var sum = 0
endclass

function Main( ) as Int32
	var counter as Counter
	var times = std.benchmark.run( function( a, b )
		counter.calls = counter.calls + 1
		counter.sum = counter.sum + a + b
	endfunction, 5, 3, 4 )
	std.io.println( "{} durations, {} calls, sum {}", times.size( ), counter.calls, counter.sum )

	var calls = 0
	var with_result = std.benchmark.run( function( )
		calls = calls + 1
		return "a String that is longer than what fits in place"
	endfunction, 3 )
	std.io.println( "{} durations, {} calls", with_result.size( ), calls )
	var none = std.benchmark.run( function( )
		calls = 0
	endfunction, 0 )
	std.io.println( "{} durations", none.size( ) )
	return 0
endfunction
