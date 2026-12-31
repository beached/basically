' EXPECT: exit 0
' OUTPUT: 3 97 98 99
' OUTPUT: 2 195 169
' OUTPUT: 4 1 2 3 4
' OUTPUT: 1 1
' OUTPUT: 8 16
' OUTPUT: 12 7 9
' OUTPUT: 3 1 0 1
' OUTPUT: 8 2 0 0
' OUTPUT: 2 98 99 3
' Numbers are in the machine's own byte order, here little endian

import std.char8_view

class K
	var id as UInt16
endclass

function show( readonly bytes as View( of Byte[] ) )
	std.io.print( bytes.size( ) )
	foreach b in bytes
		std.io.print( " {}", b as UInt8 )
	next
	std.io.println( )
endfunction

function Main( _ as String[] ) as Int32
	var text = "abc"
	show( std.as_bytes( text ) )
	var accented = "é"
	show( std.as_bytes( accented ) )

	var number = 67305985 as UInt32
	show( std.as_bytes( number ) )

	var yes = True
	show( std.as_bytes( yes ) )

	var real = 1.5
	var values = Float64[2]
	std.io.dumpln( " ", std.as_bytes( real ).size( ), std.as_bytes( values ).size( ) )

	var ints as Int32[const 3]
	ints[0] = 7
	ints[1] = 9
	var all = std.as_bytes( ints )
	std.io.dumpln( " ", all.size( ), all[0] as UInt8, all[4] as UInt8 )

	var flags = Boolean[3]
	flags[0] = True
	flags[2] = True
	show( std.as_bytes( flags ) )

	var points = CodePoint[2]
	points[0] = 2 as CodePoint
	var view = points.view( )
	var of_view = std.as_bytes( view )
	std.io.dumpln( " ", of_view.size( ), of_view[0] as UInt8, of_view[1] as UInt8, of_view[4] as UInt8 )

	var units = std.Char8View( text, 1 )
	var k as K
	k.id = 513 as UInt16
	std.io.dumpln( " ", std.as_bytes( units ).size( ), std.as_bytes( units )[0] as UInt8, std.as_bytes( units )[1] as UInt8, std.as_bytes( k.id )[0] as UInt8 + std.as_bytes( k.id )[1] as UInt8 )
	return 0
endfunction
