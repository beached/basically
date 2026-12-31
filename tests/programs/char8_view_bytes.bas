' EXPECT: exit 0
' Bytes can be viewed as Char8 units, without copying them
' OUTPUT: hello 5
' OUTPUT: hello ello
' OUTPUT: ab 2
' OUTPUT: ello 4
' OUTPUT: 1 195
' OUTPUT: 12345
import std.char8_view

function size_of( readonly bytes as View( of Byte[] ) ) as Int64
	return std.Char8View( bytes ).size( )
endfunction

function Main( _ as String[] ) as Int32
	var bytes = "hello" as Byte[]
	var all = std.Char8View( bytes )
	std.io.dumpln( " ", all as String, all.size( ) )
	std.io.dumpln( " ", bytes.char8_view( ) as String, bytes.char8_view( 1 ) as String )

	var fixed as Byte[const 2]
	fixed[0] = bytes[0]
	fixed[1] = bytes[1]
	fixed[0] = "a".code_units( )[0] as Byte
	fixed[1] = "b".code_units( )[0] as Byte
	std.io.dumpln( " ", std.Char8View( fixed ) as String, std.Char8View( fixed ).size( ) )

	var part = bytes.view( 1, 4 )
	std.io.dumpln( " ", std.Char8View( part ) as String, size_of( part ) )

	' The units need not be valid UTF-8
	var half = "é" as Byte[]
	var broken = std.Char8View( half, 0, 1 )
	std.io.dumpln( " ", broken.size( ), broken[0] as UInt8 )

	' The view is of the bytes, so it sees a change made before it
	var digits = "12345" as Byte[]
	std.io.println( std.Char8View( digits ) as String )
	return 0
endfunction
