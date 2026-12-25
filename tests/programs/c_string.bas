' EXPECT: exit 0
' OUTPUT: 0 true
' OUTPUT: 5 false 104 111
' OUTPUT: hello
' OUTPUT: true 0 true
' OUTPUT: false 0 true
' OUTPUT: false 5 101 4
' OUTPUT: 3 108 111
' OUTPUT: false
' OUTPUT: true
' OUTPUT: 5

declare function my_strlen lib "c" alias "strlen" ( s as CStringView ) as UInt64

unsafe function Main( ) as Int32
	' Default CString is empty and non-null
	var empty_cs as CString
	std.io.println( "{} {}", empty_cs.size( ), empty_cs.is_empty( ) )

	' CString from String
	var cs = CString( "hello" )
	std.io.println( "{} {} {} {}", cs.size( ), cs.is_empty( ), cs[0] as UInt8, cs[4] as UInt8 )
	std.io.println( cs.try_to_string( ).value_or( "bad" ) )

	' Default CStringView is null and empty
	var null_v as CStringView
	std.io.println( "{} {} {}", null_v.is_null( ), null_v.size( ), null_v.is_empty( ) )

	' Empty string view is non-null and empty
	var empty_str = ""
	scope
		var ev = empty_str.c_string_view( )
		std.io.println( "{} {} {}", ev.is_null( ), ev.size( ), ev.is_empty( ) )
	endscope

	' Non-empty CStringView from CString, pop_front and remove_prefix
	scope
		var v = cs.c_string_view( )
		var first = v.pop_front( )
		std.io.println( "{} {} {} {}", v.is_null( ), v.size( ) + 1, v.front( ) as UInt8, v.size( ) )
		v.remove_prefix( 1 )
		std.io.println( "{} {} {}", v.size( ), v.front( ) as UInt8, v.back( ) as UInt8 )
		var from_v = CString( v )
		std.io.println( from_v = cs )
		_ = first
	endscope

	' Non-UTF-8 bytes in CString
	var bad_bytes = { 255 as UInt8 as Byte, 65 as UInt8 as Byte } as Byte[]
	var raw_cs = CString( bad_bytes )
	std.io.println( not raw_cs.try_to_string( ).has_value( ) )

	' Pass CStringView directly to a DECLARE LIB function
	scope
		var v2 = cs.c_string_view( )
		std.io.println( my_strlen( v2 ) )
	endscope
	return 0
endfunction
