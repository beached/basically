' EXPECT: exit 0
' OUTPUT: private 2 7
' OUTPUT: lines 3 4
' OUTPUT: custom 9
' OUTPUT: tuple (1, a)
import std.binary
import std.tuple

class Range
	private var low = 0
	private var high = 10

	invariant( low <= high )

	function Set( a as Int64, b as Int64 )
		low = a
		high = b
	endfunction

	function Text( ) as String
		return std.format( "{} {}", low, high )
	endfunction
endclass

customize std.Binary( of Range )
	const allow_private = true
endcustomize

class Size
	private var width = 0
	private var height = 0

	function Size( width as Int64, height as Int64 )
		self.width = width
		self.height = height
	endfunction

	function Text( ) as String
		return std.format( "{} {}", width, height )
	endfunction
endclass

customize std.Binary( of Size )
	member width
	member height
endcustomize

class Id
	private var number = 0

	function Id( number as Int64 )
		self.number = number
	endfunction

	function Number( ) as Int64
		return number
	endfunction
endclass

customize std.Binary( of Id )
	function write( out as std.binary.Writer mutable, readonly value as Id )
		var number = value.Number( )
		out.write( number )
	endfunction

	function read( from as std.binary.Reader mutable ) as Id
		return Id( from.read( Int64 ) )
	endfunction
endcustomize

function Main( ) as Int32
	var range = Range( )
	range.Set( 2, 7 )
	std.io.println( "private {}", std.binary.decode( Range, std.binary.encode( range ) ).Text( ) )
	var size = Size( 3, 4 )
	std.io.println( "lines {}", std.binary.decode( Size, std.binary.encode( size ) ).Text( ) )
	var ids as Id[]
	ids.append( Id( 9 ) )
	std.io.println( "custom {}", std.binary.decode( Id[], std.binary.encode( ids ) )[0].Number( ) )
	var pair = std.Tuple( of Int64, String )( 1, "a" )
	std.io.println( "tuple {}", std.binary.decode( std.Tuple( of Int64, String ), std.binary.encode( pair ) ) )
	return 0
endfunction
