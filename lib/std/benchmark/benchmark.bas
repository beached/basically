' PROVIDES: std.benchmark.run
' import std.benchmark: the time that each of a number of calls takes
import std.time

namespace std.benchmark
	' Calls work( ...args ) runs times to warm up, then runs times more, and gives
	' how long each of those took.  The optimizer has to make what work gives
	function run( work, runs as Int64, ...args ) as std.time.Duration[]
		for n = 0 to runs
			__call( work, ...args )
		next
		var times = std.time.Duration[runs]
		for n = 0 to runs
			var start = std.time.now( )
			__call( work, ...args )
			times[n] = std.time.now( ) - start
		next
		return times
	endfunction

	' Calls work with arguments that the optimizer has to have made
	function __call( work, ...args )
		foreach value in args
			std.optimization.do_not_optimize( value )
		next
		when std.refl.is_valid( std.optimization.do_not_optimize( work( ...args ) ) ) then
			std.optimization.do_not_optimize( work( ...args ) )
		else
			work( ...args )
		endwhen
	endfunction
endnamespace
