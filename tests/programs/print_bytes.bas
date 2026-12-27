' EXPECT: exit 0
' OUTPUT: 0a ff
' OUTPUT: {68, c3, a9} {}
' OUTPUT: {00, 0f, 10}
' OUTPUT: Packet { kind = 07, data = {01, 80} }
' OUTPUT: [  0a]
' Bytes print as two hex digits
class Packet
	var kind = 7u8 as Byte
	var data as Byte[]
endclass

function Main( ) as Int32
	std.io.println( "{} {}", 10u8 as Byte, 255u8 as Byte )
	var none as Byte[]
	std.io.println( "{} {}", "h\u00E9" as Byte[], none )
	var few as Byte[const 3]
	few[1] = 15u8 as Byte
	few[2] = 16u8 as Byte
	std.io.println( few )
	var packet as Packet
	packet.data = { 1u8 as Byte, 128u8 as Byte }
	std.io.println( packet )
	std.io.println( "[{:>4}]", 10u8 as Byte )
	return 0
endfunction
