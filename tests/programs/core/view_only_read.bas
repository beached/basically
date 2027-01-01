' EXPECT: exit 0
' OUTPUT: 2 9
' A method that keeps none of a view it is given can be given a view of a local,
' even when its object can hold one, and what the view is of stays free to change
import std.sink

class Fixed
	var into as MutableView( of Byte[] )
	var count = 0

	function Fixed( )
	endfunction

	function Fixed( v as MutableView( of Byte[] ) )
		into = v
	endfunction

	function write( readonly bytes as View( of Byte[] ) )
		foreach b in bytes
			into[count] = b
			count = count + 1
		next
	endfunction
endclass

class Writer( of Out )
	var out as Out

	function Writer( sink as Out )
		out = sink
	endfunction

	function put( readonly bytes as View( of Byte[] ) )
		std.Sink( of Out )( ).write( out, bytes )
	endfunction

	function number( value as Int64 )
		var buffer = Byte[32]
		_ = std.numeric.to_chars( buffer.mutable_view( ), value )
		put( buffer.view( 0, 1 ) )
	endfunction
endclass

function write_number( of W )( writer as W mutable, value as Int64 )
	var buffer = Byte[32]
	_ = std.numeric.to_chars( buffer.mutable_view( ), value )
	writer.put( buffer.view( 0, 1 ) )
endfunction

class Total
	var part as View( of Int64[] )
	var total = 0

	function count( v as View( of Int64[] ) )
		total = total + v.size( )
	endfunction
endclass

function Main( _ as String[] ) as Int32
	var store = Byte[16]
	var writer = Writer( of Fixed )( Fixed( store.mutable_view( ) ) )
	writer.number( 7 )
	write_number( writer, 8 )

	var t as Total
	var a = Int64[4]
	t.count( a.view( ) )
	a.append( 1 )
	t.count( a.view( ) )
	a.append( 1 )
	std.io.dumpln( " ", writer.out.count, t.total )
	return 0
endfunction
