' EXPECT: exit 0
' OUTPUT: 3 true 123
' OUTPUT: 2 23 2 23
' OUTPUT: 3 123 3 123 3 123 3 123
' OUTPUT: 2 45
' OUTPUT: 2 78
' OUTPUT: 3 1230
' OUTPUT: 4 true $123 $123
' OUTPUT: false 0
import std.char8_view

' A number of the program's own, that from_chars and to_chars can use
class Money
	var amount = 0

	function from_chars( units, start as Int64 = 0, scale as Int64 = 1 ) as std.numeric.ParseResult
		var at = start
		var total = 0
		while at < units.size( )
			readonly var digit = ( units[at] as UInt8 ) as Int64 - 48
			if digit < 0 or digit > 9 then
				break
			endif
			total = total * 10 + digit
			at += 1
		wend
		if at = start then
			return std.numeric.ParseResult( 0, std.numeric.ParseResult.not_a_number )
		endif
		amount = total * scale
		return std.numeric.ParseResult( at - start, std.numeric.ParseResult.parsed )
	endfunction

	function to_chars( units mutable, start as Int64 = 0 ) as std.numeric.FormatResult
		readonly var text = ( "$" + amount as String ).code_units( )
		if text.size( ) > units.size( ) - start then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		alias Unit = std.refl.elementtype( std.refl.typeof( units ) )
		for i = 0 to text.size( )
			units[start + i] = ( text[i] as UInt8 ) as Unit
		next
		return std.numeric.FormatResult( text.size( ), std.numeric.FormatResult.written )
	endfunction
endclass

function Main( )
	var money = Money( )
	readonly var result = std.numeric.from_chars( "123", money )
	std.io.println( "{} {} {}", result.count, result.ok( ), money.amount )

	' start is in Chars, also of text that is not ASCII
	readonly var ascii = std.numeric.from_chars( "123", money, 1 )
	std.io.print( "{} {} ", ascii.count, money.amount )
	readonly var accented = std.numeric.from_chars( "é23é", money, 1 )
	std.io.println( "{} {}", accented.count, money.amount )

	readonly var units = "123".code_units( )
	readonly var bytes = "123" as Byte[]
	readonly var a = std.numeric.from_chars( units, money )
	std.io.print( "{} {} ", a.count, money.amount )
	readonly var b = std.numeric.from_chars( bytes, money )
	std.io.print( "{} {} ", b.count, money.amount )
	scope
		readonly var view = units.view( 0, 3 )
		readonly var c = std.numeric.from_chars( view, money )
		std.io.print( "{} {} ", c.count, money.amount )
	endscope
	readonly var d = std.numeric.from_chars( units.char8_view( ), money )
	std.io.println( "{} {}", d.count, money.amount )

	readonly var e = std.numeric.from_chars( "x45", money, 1 )
	std.io.println( "{} {}", e.count, money.amount )
	readonly var more = "78".code_units( )
	readonly var f = std.numeric.from_chars( more.char8_view( ), money )
	std.io.println( "{} {}", f.count, money.amount )

	' Further arguments go to the method
	readonly var g = std.numeric.from_chars( "123", money, 0, 10 )
	std.io.println( "{} {}", g.count, money.amount )

	money.amount = 123
	var out = Char8[8]
	var bytes_out = Byte[8]
	readonly var written = std.numeric.to_chars( out, money )
	_ = std.numeric.to_chars( bytes_out, money, 2 )
	std.io.println( "{} {} {} {}", written.count, written.ok( ), String( out.slice( 0, 4 ) ), bytes_out.slice( 2, 4 ) as String )
	var small = Char8[2]
	readonly var refused = std.numeric.to_chars( small, money )
	std.io.println( "{} {}", refused.ok( ), refused.count )
endfunction
