' Interpolated strings: $"text {expression:spec}"

class Item
	var name as String
	var price as Float64
	var count as Int64
endclass

function Label( text as String ) as String
	return $"<{text}>"
endfunction

function Main( ) as Int32
	var name = "Ann"
	var cart = { Item( "Coffee", 4.50, 2 ), Item( "Muffin", 3.25, 1 ) }

	' Any expression can go in the braces
	std.io.println( $"{name} has {cart.size( )} kinds of item" )

	' A spec after a : is the same as std.format's: width, alignment, precision
	foreach item in cart
		std.io.println( $"{item.name:<10}|{item.count:>3} x ${item.price:.2} = {item.price * item.count as Float64:>6.2}" )
	next

	' Strings, and other interpolated strings, need no escapes inside the braces
	std.io.println( $"{Label( "total" )} {$"[{cart.size( ):03}]"}" )

	' {{ and }} are braces
	std.io.println( $"{{name}} is {name}" )

	' An array literal that starts a hole needs a space after the {
	std.io.println( $"second of three: { {10, 20, 30}[1] }" )

	' The result is an ordinary String
	const version = 3
	const banner = $"version {version}"
	var greeting = $"Hello, {name}! " + banner
	std.io.println( greeting )

	' A comment after the code, and a ' in the text, are both fine
	std.io.println( $"it's {name}'s turn" ) ' like this one
	' Only a comment inside the braces, as in $"{name ' who}", is an error
	return 0
endfunction
