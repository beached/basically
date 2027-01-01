' EXPECT: exit 0
' OUTPUT: 2 9
' OUTPUT: refused: the invariant of Range does not hold: low <= high
' OUTPUT: true false
import std.binary

class Range
	private var low = 0
	private var high = 0

	function Range( )
	endfunction

	function Range( low as Int64, high as Int64 )
		self.low = low
		self.high = high
	endfunction

	function Low( ) as Int64
		return low
	endfunction

	function High( ) as Int64
		return high
	endfunction

	invariant( low <= high )
endclass

customize std.Binary( of Range )
	const allow_private = true
endcustomize

function Main( ) as Int32
	var range = std.binary.decode( Range, std.binary.encode( Range( 2, 9 ) ) )
	std.io.println( "{} {}", range.Low( ), range.High( ) )

	' A Range is its low and then its high, so this one has low above high
	var bytes = std.binary.encode( 100 )
	foreach byte in std.binary.encode( 9 )
		bytes.append( byte )
	next
	try
		_ = std.binary.decode( Range, bytes )
	catch( error as std.binary.DecodeError )
		std.io.println( "refused: {}", error )
	endtry
	std.io.println( "{} {}", std.refl.has_invariant( Range ), std.refl.has_invariant( Int64 ) )
	return 0
endfunction
