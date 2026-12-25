' EXPECT: exit 0
' OUTPUT: url=https|example.com:8080|/a/b|k=1&v=2|top
' OUTPUT: csv=[1][2][3][4]
' OUTPUT: basic=hello,5,104,111,0
' OUTPUT: sources=abc|xyz|abc|xyz|bc
' OUTPUT: trim=[hi][hi][hi][5][6][hello][hello]
' OUTPUT: pop=he|ld|l|o|
' OUTPUT: back=d|c|a::b|b|a::
' OUTPUT: try=0|a|bc|none|bc|c|a|none|a
' OUTPUT: while=123|abc|456|def
' OUTPUT: search=2|5|1|4|2|4|0|6
' OUTPUT: queries=true,true,true,true,true,true,true
' OUTPUT: cmp=true,true,true,true,true,true
' OUTPUT: hash_eq=true
' OUTPUT: utf8=true,false
' OUTPUT: num=true,42,2
' OUTPUT: inner_sep=foo|bar
' OUTPUT: ctor=hello|llo|abc|bc|xyz
' OUTPUT: after_scope=hello!

import std.char8_view

function IsDigit( c as Char8 ) as Boolean
	var b = c as UInt8
	return b >= 48 as UInt8 and b <= 57 as UInt8
endfunction

function IsAlpha( c as Char8 ) as Boolean
	var b = c as UInt8
	return ( b >= 65 as UInt8 and b <= 90 as UInt8 ) or ( b >= 97 as UInt8 and b <= 122 as UInt8 )
endfunction

function PopToken( v as std.Char8View mutable ) as String
	return v.pop_front_until( "," ).trim_copy( ) as String
endfunction

function Main( ) as Int32
	' 1. URL parsing (classic daw::string_view example)
	var url = "https://example.com:8080/a/b?k=1&v=2#top"
	scope
		var v = url.char8_view( )
		var scheme = v.pop_front_until( "://" )
		var authority = v.pop_front_until_any( "/?#", false )
		var path = v.pop_front_until_any( "?#" )
		var query = v.pop_front_until( "#" )
		var fragment = v
		std.io.println( "url={}|{}|{}|{}|{}", scheme, authority, path, query, fragment )
	endscope

	' 2. CSV splitting with pop_front_until + trim_copy
	var csv = " 1 , 2 , 3 , 4 "
	scope
		var v = csv.char8_view( )
		std.io.print( "csv=" )
		while not v.is_empty( )
			var part = v.pop_front_until( "," ).trim_copy( )
			std.io.print( "[{}]", part )
		wend
		std.io.println( "" )
	endscope

	' 3. Basic access, foreach, clear, empty default Char8View
	var hello = "hello"
	scope
		var v = hello.char8_view( )
		var empty_v as std.Char8View
		var sum = 0 as Int64
		foreach c in v
			sum = sum + ( c as UInt8 as Int64 )
		next
		std.io.println( "basic={},{},{},{},{}", v, v.size( ), v.front( ) as UInt8, v.back( ) as UInt8, empty_v.size( ) )
		if sum <> 532 or not empty_v.is_empty( ) then
			return 1
		endif
		v.clear( )
		if not v.is_empty( ) then
			return 2
		endif
	endscope

	' 4. Creation from Char8[], Char8[const N], View( of Char8[] ), MutableView( of Char8[] ), Char8View
	var arr = { 97 as Char8, 98 as Char8, 99 as Char8 }
	var fixed as Char8[const 3]
	fixed[0] = 120 as Char8
	fixed[1] = 121 as Char8
	fixed[2] = 122 as Char8
	scope
		var v1 = arr.char8_view( )
		var v2 = fixed.char8_view( )
		var av = arr.view( )
		var v3 = av.char8_view( )
		var v5 = v1.char8_view( 1, 2 )
		std.io.print( "sources={}|{}|{}|", v1, v2, v3 )
		scope
			' check v5 before leaving outer scope
			_ = v5.size( )
		endscope
	endscope
	scope
		var fmv = fixed.mutable_view( )
		var v4 = fmv.char8_view( )
		var v5 = arr.char8_view( 1, 2 )
		std.io.println( "{}|{}", v4, v5 )
	endscope

	' 5. Trimming
	var padded = " \t hi \r\n "
	var custom_pad = "---hello---"
	scope
		var v = padded.char8_view( )
		var t1 = v.trim_copy( )
		var tp = v.trim_prefix_copy( )
		var ts = v.trim_suffix_copy( )
		var v2 = v
		v2.trim( )
		var cv = custom_pad.char8_view( )
		var ct1 = cv.trim_copy( "-" )
		var cv2 = cv
		cv2.trim( "-" )
		var v3 = padded.char8_view( )
		v3.trim_prefix( )
		v3.trim_suffix( )
		std.io.println( "trim=[{}][{}][{}][{}][{}][{}][{}]", t1, v2, v3, ts.size( ), tp.size( ), ct1, cv2 )
	endscope

	' 6. pop_front / pop_back / remove_prefix / remove_suffix / resize
	var word = "hello world"
	scope
		var v = word.char8_view( )
		var p1 = v.pop_front( 2 )
		var p2 = v.pop_back( 2 )
		v.remove_prefix( )
		v.remove_suffix( 4 )
		var c1 = v.pop_front( )
		var c2 = v.pop_back( )
		v.resize( 100 )
		v.remove_prefix( 100 )
		std.io.println( "pop={}|{}|{}|{}|{}", p1, p2, Char( c1 as UInt8 as UInt32 as CodePoint ), Char( c2 as UInt8 as UInt32 as CodePoint ), v )
	endscope

	' 7. pop_back_until (discard true/false)
	var path_s = "a::b::c::d"
	scope
		var v = path_s.char8_view( )
		var b1 = v.pop_back_until( "::" )
		var b2 = v.pop_back_until( "::" )
		var rest = v
		var v2 = rest
		var b3 = v2.pop_back_until( 58 as Char8, false )
		std.io.println( "back={}|{}|{}|{}|{}", b1, b2, rest, b3, v2 )
	endscope

	' 8. try_pop_front_until & try_pop_back_until (with Optional( of Char8View ))
	var ts_str = ",a,bc"
	scope
		var v = ts_str.char8_view( )
		var o0 = v.try_pop_front_until( "," )
		var o1 = v.try_pop_front_until( "," )
		var o2 = v.try_pop_front_until( "," )
		var v_back = "a/b/c"
		var vb = v_back.char8_view( )
		var ob1 = vb.try_pop_back_until( "/" )
		_ = vb.try_pop_back_until( "/" )
		var ob2 = vb.try_pop_back_until( "/" )
		var none1 = "none"
		if o2.has_value( ) then
			none1 = "bad"
		endif
		var none2 = "none"
		if ob2.has_value( ) then
			none2 = "bad"
		endif
		std.io.println( "try={}|{}|{}|{}|{}|{}|{}|{}|{}", o0.value( ).size( ), o1.value( ), v, none1, v, ob1.value( ), vb, none2, vb )
	endscope

	' 9. pop_front_while / pop_back_while / remove_*_while
	var mix = "123abc456"
	var mix2 = "def789"
	scope
		var v = mix.char8_view( )
		var d1 = v.pop_front_while_if( IsDigit )
		var a1 = v.pop_front_while_if( IsAlpha )
		var d2 = v.pop_back_while( "0123456789" )
		var v2 = mix2.char8_view( )
		v2.remove_suffix_while_if( IsDigit )
		std.io.println( "while={}|{}|{}|{}", d1, a1, d2, v2 )
	endscope

	' 10. Searching: find, rfind, find_first_of, find_last_of, find_first_not_of, find_last_not_of
	var hay = "abccba!"
	scope
		var v = hay.char8_view( )
		var f1 = v.find( "cc" ).value( )
		var f2 = v.rfind( 97 as Char8 ).value( )
		var f3 = v.find_first_of( "bc" ).value( )
		var f4 = v.find_last_of( "bc" ).value( )
		var f5 = v.find_first_not_of( "abc" )
		var f6 = v.find_first_not_of( "ab" ).value( )
		var f7 = v.find_last_not_of( "a!" ).value( )
		var f8 = v.find_first_of_if( function( c as Char8 ) ( c = 97 as Char8 ) ).value( )
		var f9 = v.find_last_of_if( function( c as Char8 ) ( c = 33 as Char8 ) ).value( )
		if not f5.has_value( ) or f5.value( ) <> 6 then
			return 3
		endif
		std.io.println( "search={}|{}|{}|{}|{}|{}|{}|{}", f1, f2, f3, f4, f6, f7, f8, f9 )
	endscope

	' 11. Queries: starts_with, ends_with, contains, all_of, all_of_if
	var q = "foobar"
	var digits = "012345"
	scope
		var v = q.char8_view( )
		var dv = digits.char8_view( )
		std.io.println( "queries={},{},{},{},{},{},{}", v.starts_with( "foo" ), v.starts_with( 102 as Char8 ), v.ends_with( "bar" ), v.ends_with( 114 as Char8 ), v.contains( "oba" ), dv.all_of( "0123456789" ), dv.all_of_if( IsDigit ) )
	endscope

	' 12. Comparisons (Char8View vs Char8View, Char8View vs String, String vs Char8View)
	var s_a = "apple"
	var s_b = "banana"
	scope
		var va = s_a.char8_view( )
		var vb = s_b.char8_view( )
		std.io.println( "cmp={},{},{},{},{},{}", va = "apple", "apple" = va, va < vb, va < "banana", "apple" < vb, ( va <=> vb ) < 0 )
	endscope

	' 13. Hashing: equal Char8Views produce equal hashes
	var long_s = "this is a longer heap-allocated string for hashing and SIMD search"
	var long_s2 = "this is a longer heap-allocated string for hashing and SIMD search"
	scope
		var lv = long_s.char8_view( )
		var lv2 = long_s2.char8_view( )
		std.io.println( "hash_eq={}", std.hash( lv ) = std.hash( lv2 ) )
		if lv.find( "SIMD" ).value( ) <> 55 then
			return 4
		endif
	endscope

	' 14. try_to_string (valid and invalid UTF-8)
	var valid_u = { 104 as Char8, 105 as Char8 }
	var invalid_u = { 255 as Char8, 254 as Char8 }
	scope
		var vv = valid_u.char8_view( )
		var iv = invalid_u.char8_view( )
		std.io.println( "utf8={},{}", vv.try_to_string( ).has_value( ), iv.try_to_string( ).has_value( ) )
	endscope

	' 15. std.numeric.from_chars on Char8View
	var num_s = "42px"
	scope
		var nv = num_s.char8_view( )
		var parsed = 0 as Int64
		var res = std.numeric.from_chars( nv, parsed )
		std.io.println( "num={},{},{}", res.ok( ), parsed, res.count )
	endscope

	' 16. Delimiter Char8View in inner scope used with outer Char8View
	var outer_s = "foo::bar"
	scope
		var ov = outer_s.char8_view( )
		var first_part = ""
		scope
			var sep = "::"
			var sep_v = sep.char8_view( )
			first_part = ov.pop_front_until( sep_v ) as String
		endscope
		std.io.println( "inner_sep={}|{}", first_part, ov )
	endscope

	' 17. Constructor syntax: std.Char8View( s ), std.Char8View( s, start, count ), std.Char8View( units ), std.Char8View( fixed )
	scope
		var c1 = std.Char8View( hello )
		var c2 = std.Char8View( hello, 2 )
		var c3 = std.Char8View( arr )
		var c4 = std.Char8View( arr, 1, 2 )
		var c5 = std.Char8View( fixed )
		std.io.println( "ctor={}|{}|{}|{}|{}", c1, c2, c3, c4, c5 )
	endscope

	' 18. Passing Char8View as mutable parameter + lock released after endscope
	scope
		var hv = hello.char8_view( )
		_ = PopToken( hv )
	endscope
	hello.append( "!" )
	std.io.println( "after_scope={}", hello )

	return 0
endfunction
