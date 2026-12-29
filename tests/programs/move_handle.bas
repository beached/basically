' EXPECT: exit 0
' FLAGS: --allow-reserved
' OUTPUT: number 42 1.5 true
' OUTPUT: text moved to a handle and back, kept
' OUTPUT: array 3 6
' OUTPUT: lambda 16
' OUTPUT: class made 1
' OUTPUT: class in memory 1
' OUTPUT: class out 1
' OUTPUT: destroyed 1
' OUTPUT: generic 2 two
' Values are moved into memory the compiler does not manage, and out again.
' Each is destroyed once, by whoever has it last

declare function malloc lib "c" ( size as UInt64 ) as Handle
declare function free lib "c" ( memory as Handle )

' Cannot be copied, as it has a Handle
class Owner
	private var memory as Handle
	var id = 0

	function Owner( id as Int64 )
		self.id = id
	endfunction

	unsafe function ~Owner( )
		std.io.dumpln( " ", "destroyed", id )
	endfunction
endclass

unsafe function Room( of T )( value as T ) as Handle
	return malloc( std.refl.sizeof( value ) as UInt64 )
endfunction

unsafe function Numbers( )
	var at = malloc( 8 )
	__MoveToHandle( at, 42 )
	var whole = __MoveFromHandle( Int64, at )
	__MoveToHandle( at, 1.5 )
	var real = __MoveFromHandle( Float64, at )
	__MoveToHandle( at, true )
	std.io.dumpln( " ", "number", whole, real, __MoveFromHandle( Boolean, at ) )
	free( at )
endfunction

unsafe function Texts( )
	var kept = "kept"
	var text = "moved to a handle and back,"
	var at = Room( text )
	__MoveToHandle( at, text )
	var back = __MoveFromHandle( String, at )
	' A value that is used again is copied in
	__MoveToHandle( at, kept )
	var copy = __MoveFromHandle( String, at )
	free( at )
	std.io.dumpln( " ", "text", back, copy )
endfunction

unsafe function Arrays( )
	var values = { 1, 2, 3 }
	var at = Room( values )
	__MoveToHandle( at, values )
	var back = __MoveFromHandle( Int64[], at )
	free( at )
	std.io.dumpln( " ", "array", back.size( ), back[0] + back[1] + back[2] )
endfunction

unsafe function Lambdas( )
	var values = { 5, 5, 5 }
	var sum = function( ) 1 + values[0] + values[1] + values[2]
	var at = Room( sum )
	__MoveToHandle( at, sum )
	var back = __MoveFromHandle( std.refl.typeof( sum ), at )
	free( at )
	std.io.dumpln( " ", "lambda", back( ) )
endfunction

unsafe function Classes( )
	var owner = Owner( 1 )
	std.io.dumpln( " ", "class made", owner.id )
	var at = Room( owner )
	__MoveToHandle( at, owner )
	std.io.dumpln( " ", "class in memory", 1 )
	var back = __MoveFromHandle( Owner, at )
	free( at )
	std.io.dumpln( " ", "class out", back.id )
endfunction

' The task and channel types keep a T this way
class Cell( of T )
	private var at as Handle

	unsafe function put( value as T )
		at = malloc( std.refl.sizeof( T ) as UInt64 )
		__MoveToHandle( at, value )
	endfunction

	unsafe function get( ) as T
		var value = __MoveFromHandle( T, at )
		free( at )
		return value
	endfunction
endclass

unsafe function Generics( )
	var number as Cell( of Int64 )
	var text as Cell( of String )
	number.put( 2 )
	text.put( "two" )
	std.io.dumpln( " ", "generic", number.get( ), text.get( ) )
endfunction

unsafe function Main( ) as Int32
	Numbers( )
	Texts( )
	Arrays( )
	Lambdas( )
	Classes( )
	Generics( )
	return 0
endfunction
