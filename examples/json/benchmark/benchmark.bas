' Times work with std.benchmark, and prints the results as JSON Link's
' benchmarks do
import std.benchmark
import std.time

namespace benchmark
	' A time in nanoseconds, in the largest unit that it is one of
	private function time_text( ns as Float64 ) as String
		var value = ns * 1000000.0
		foreach unit in { "fs", "ps", "ns", "us", "ms" }
			if value < 1000.0 then
				return std.format( "{:.2}{}", value, unit )
			endif
			value = value / 1000.0
		next
		return std.format( "{:.2}s", value )
	endfunction

	private function si_text( amount as Float64, digits as Int64, units as String[] ) as String
		var value = amount
		var n = 0
		while value >= 1000.0 and n + 1 < units.size( )
			value = value / 1000.0
			n = n + 1
		wend
		if digits = 1 then
			return std.format( "{:.1}{}", value, units[n] )
		endif
		return std.format( "{:.2}{}", value, units[n] )
	endfunction

	private function byte_text( bytes as Float64, digits as Int64 ) as String
		return si_text( bytes, digits, { "", "K", "M", "G", "T", "P" } )
	endfunction

	private function count_text( count as Float64, digits as Int64 ) as String
		return si_text( count, digits, { "", "kilo", "mega", "giga", "tera", "peta" } )
	endfunction

	private function print_run( name as String, ns as Float64, bytes as Int64, digits as Int64 )
		var per_second = 1000000000.0 / std.math.max( ns, 1.0 )
		std.io.println( "{} time: {}\tthroughput: {}B/s\titems/s: {} items/s", name, time_text( ns ), byte_text( per_second * ( bytes as Float64 ), 2 ), count_text( std.math.floor( per_second ), digits ) )
	endfunction

	' Times runs calls of work, after as many to warm up, and prints the least,
	' mean and greatest of the times.  bytes is the size of the data that one
	' call handles
	function run( title as String, bytes as Int64, work, runs as Int64 = 250 )
		var times = std.benchmark.run( work, runs )
		var least = times[0].nanoseconds( ) as Float64
		var most = least
		var total = 0.0
		foreach time in times
			var took = time.nanoseconds( ) as Float64
			least = std.math.min( least, took )
			most = std.math.max( most, took )
			total = total + took
		next
		var mean = total / ( times.size( ) as Float64 )

		std.io.println( "Benchmark Run: {}", title )
		print_run( "min", least, bytes, 2 )
		print_run( "avg", mean, bytes, 2 )
		print_run( "max", most, bytes, 1 )
		var size = bytes as Float64
		std.io.println( "min time/byte: {}\tavg time/byte: {}\tmax time/byte: {}", time_text( least / size ), time_text( mean / size ), time_text( most / size ) )
		std.io.println( "total time: {}\tdata size: {}B\tnumber of runs: {}", time_text( total ), byte_text( size, 1 ), times.size( ) )
		std.io.println( )
	endfunction
endnamespace
