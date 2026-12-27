' EXPECT: exit 0
' OUTPUT: parse 10 at 1
' OUTPUT: parse 100 at 2
' OUTPUT: 10 200 2
' OUTPUT: 2;4;9;1;2;
' OUTPUT: []
' ...expression as an argument: an argument for each of a pack's, in which
' the pack's name stands for it.  They are evaluated left to right
class Parsed
	var a as Int64
	var b as Int64
	var count as String
endclass

function Parse( position as Int64 mutable, scale as Int64 ) as Int64
	position = position + 1
	std.io.println( "parse {} at {}", scale, position )
	return position * scale
endfunction

function Text( value ) as String
	return value as String
endfunction

function Make( ...args ) as Parsed
	var position = 0
	return Parsed( ...Parse( position, args ), Text( args.size( ) ) )
endfunction

function Show( ...args ) as String
	var text = ""
	foreach value in args
		text = text + value as String + ";"
	next
	return text
endfunction

function Twice( ...args ) as String
	return Show( ...args + args, 9, ...Text( args ) )
endfunction

function Nothing( ...args ) as String
	return Show( ...Text( args ) )
endfunction

function Main( ) as Int32
	var parsed = Make( 10, 100 )
	std.io.println( "{} {} {}", parsed.a, parsed.b, parsed.count )
	std.io.println( Twice( 1, 2 ) )
	std.io.println( "[{}]", Nothing( ) )
	return 0
endfunction
