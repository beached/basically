' EXPECT: exit 0
' NATIVE ONLY
' OUTPUT: main once
' OUTPUT: 20 40
' OUTPUT: 1000000
import std.process
import std.task

class Item
	var name = ""
	var sizes as Int64[]
endclass

function Total( readonly items as Item[], scale as Int64 ) as Int64
	var total = 0
	foreach item in items
		foreach size in item.sizes
			total += size * scale
		next
	next
	return total
endfunction

unsafe function Outer( n as Int64 ) as Int64
	var items as Item[]
	items.append( Item( ) )
	items[0].sizes = { n, n }
	return std.task.wait( std.process.isolate( Total, items, 10 ) )
endfunction

unsafe function Main( ) as Int32
	std.io.println( "main once" )
	var first = std.process.isolate( Outer, 1 )
	var second = std.process.isolate( Outer, 2 )
	std.io.println( "{} {}", std.task.wait( first ), std.task.wait( second ) )
	var big = Int64[0]
	big.resize( 1000000 )
	std.io.println( std.task.wait( std.process.isolate( function( readonly values as Int64[] ) values.size( ), big ) ) )
	return 0
endfunction
