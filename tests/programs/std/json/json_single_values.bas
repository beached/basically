' EXPECT: exit 0
' OUTPUT: 250
' OUTPUT: {"price":250,"fees":[5,7],"code":"#a","shade":"dark"}
' OUTPUT: 250 7 9 #a dark
' OUTPUT: {"cents":250}
' OUTPUT: 250
' OUTPUT: 0 unexpected_token
' Classes written as one JSON value
import std.json

enum Shade
	light
	dark
endenum

class Money
	private var total as Int64

	function Money( cents as Int64 )
		total = cents
	endfunction

	function cents( ) as Int64
		return total
	endfunction
endclass

@std.json.as_value
customize std.json.Mapping( of Money )
	function cents( readonly money as Money ) as Int64
		return money.cents( )
	endfunction

	function construct( cents as Int64 ) as Money
		return Money( cents )
	endfunction
endcustomize

' The same type as an object, where it is asked for
customize std.json.Mapping( of Money ) as Spelled
	function cents( readonly money as Money ) as Int64
		return money.cents( )
	endfunction
endcustomize

class Code
	var letter = "a"
endclass

@std.json.as_value
customize std.json.Mapping( of Code )
	function text( readonly code as Code ) as String
		return "#" + code.letter
	endfunction

	function construct( text as String ) as Code
		var code as Code
		code.letter = text
		return code
	endfunction
endcustomize

class Paint
	var shade = Shade.dark
endclass

@std.json.as_value
customize std.json.Mapping( of Paint )
	@std.json.enum_string
	function shade( readonly paint as Paint ) as Shade
		return paint.shade
	endfunction

	function construct( shade as Shade ) as Paint
		return Paint( shade )
	endfunction
endcustomize

class Order
	var price = Money( 250 )
	var fees as Money[]
	var tip as Optional( of Money )
	var code as Code
	var shade as Paint
endclass

function Main( ) as Int32
	std.io.println( std.json.to_json( Money( 250 ) ) )

	var order as Order
	order.fees.append( Money( 5 ) )
	order.fees.append( Money( 7 ) )
	std.io.println( std.json.to_json( order ) )

	var back = std.json.from_json( Order, "{\"price\":250,\"fees\":[5,7],\"tip\":9,\"code\":\"#a\",\"shade\":\"dark\"}" )
	std.io.println( "{} {} {} {} {}", back.price.cents( ), back.fees[1].cents( ), back.tip.value( ).cents( ), back.code.letter, back.shade.shade )

	std.io.println( std.json.to_json( Money( 250 ), Spelled ) )
	std.io.println( std.json.from_json( Money, " 250 " ).cents( ) )

	try
		_ = std.json.from_json( Money, "\"250\"" )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
	return 0
endfunction
