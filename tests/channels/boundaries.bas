' Run by tests/channels.cmake, with probe.bas as std.probe.  A value of at most
' 256 bytes and 16-byte alignment is kept in the channel's slot, and any other on
' the heap, so the slot is a pointer.  The script looks at the slots' sizes too
import std.probe

class Bytes255
	var data as UInt8[const 255]

	function Bytes255( )
	endfunction
endclass

class Bytes256
	var data as UInt8[const 256]

	function Bytes256( )
	endfunction
endclass

class Bytes257
	var data as UInt8[const 257]

	function Bytes257( )
	endfunction
endclass

class Aligned16
	var x as std.simd.Int64x2

	function Aligned16( )
	endfunction
endclass

class Aligned32
	var x as std.simd.Int64x4

	function Aligned32( )
	endfunction
endclass

function Main( ) as Int32
	var small = Bytes255( )
	small.data[254] = 5
	var got255 = std.probe.through( small, small, small )
	var exact = Bytes256( )
	exact.data[255] = 6
	var got256 = std.probe.through( exact, exact, exact )
	var large = Bytes257( )
	large.data[256] = 7
	var got257 = std.probe.through( large, large, large )
	std.io.println( "{} {} {}", got255.data[254], got256.data[255], got257.data[256] )
	var two = Aligned16( )
	two.x = std.simd.Int64x2( 8 )
	var got16 = std.probe.through( two, two, two )
	var four = Aligned32( )
	four.x = std.simd.Int64x4( 9 )
	var got32 = std.probe.through( four, four, four )
	std.io.println( "{} {}", got16.x[1], got32.x[3] )
	return 0
endfunction
