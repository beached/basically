' EXPECT: exit 0
' OUTPUT: failures 0
import std.json

' from_json_simd gives what from_json does, whatever falls on a block or window
' boundary
class Item
	var id = 0
	var name = ""
	var flags as Boolean[]
endclass

class Doc
	var items as Item[]
	var last = 0
endclass

' What reading text gives, as JSON or as the reason it was refused
function plain( readonly text as String ) as String
	try
		return std.json.to_json( std.json.from_json( Doc, text ) )
	catch( e as std.json.ParseError )
		_ = e
		return "error"
	endtry
endfunction

function indexed( readonly text as String ) as String
	try
		return std.json.to_json( std.json.from_json_simd( Doc, text ) )
	catch( e as std.json.ParseError )
		_ = e
		return "error"
	endtry
endfunction

' A member that Doc does not use, holding skipped, after pad bytes of space
function document( pad as Int64, readonly skipped as String, count as Int64 ) as String
	var text = "{"
	for n = 0 to pad
		text = text + " "
	next
	text = text + "\"extra\":" + skipped + ",\"items\":["
	for n = 0 to count
		if n > 0 then
			text = text + ","
		endif
		text = text + "{\"id\": 1,\n\t\"other\":[{\"a\\\\\":\"}]\\\"\"},[],{}], \"name\":\"n\\\\\\\"{}é\",\"flags\":[true,false]}"
	next
	return text + "], \"last\": 7}"
endfunction

function check( readonly text as String, failures as Int64 mutable )
	readonly var a = plain( text )
	readonly var b = indexed( text )
	if a <> b then
		failures = failures + 1
		if failures < 5 then
			std.io.println( "differ: {}\n{}\n{}", text, a, b )
		endif
	endif
endfunction

function Main( ) as Int32
	var failures = 0
	var good as String[]
	good.append( "1" )
	good.append( "\"a\\\\\\\"b\"" )
	good.append( "[1,[2,{\"x\":[]}],\"]\"]" )
	good.append( "{\"a\":{},\"b\":[null,-1.5e3]}" )
	good.append( "[]" )
	foreach skipped in good
		for pad = 0 to 140
			check( document( pad, skipped, 3 ), failures )
		next
	next
	' Many entries, so the window is filled many times
	check( document( 0, "[1,2]", 300 ), failures )
	' A skipped value that is larger than the window
	var large = "["
	for n = 0 to 3000
		large = large + "{\"k\":\"v\"},"
	next
	check( document( 0, large + "0]", 100 ), failures )

	var bad as String[]
	bad.append( "[1,]" )
	bad.append( "{\"a\":1,}" )
	bad.append( "[1 2]" )
	bad.append( "{\"a\" 1}" )
	bad.append( "{a:1}" )
	bad.append( "[1}" )
	bad.append( "{\"a\":1]" )
	bad.append( "[" )
	bad.append( "\"" )
	bad.append( "[\"a]" )
	bad.append( "" )
	bad.append( "," )
	bad.append( ":" )
	bad.append( "]" )
	bad.append( "x" )
	bad.append( "[1,,2]" )
	bad.append( "{,}" )
	bad.append( "{\"a\":}" )
	bad.append( "\"a\"x" )
	foreach skipped in bad
		for pad = 0 to 70
			check( document( pad, skipped, 2 ), failures )
		next
	next

	' Every way of cutting a document short
	readonly var whole = document( 3, "[1,{\"a\":\"b\"}]", 3 )
	var bytes as Byte[]
	readonly var units = std.as_bytes( whole )
	for n = 0 to units.size( )
		bytes.append( units[n] )
	next
	while not bytes.is_empty( )
		_ = bytes.pop( )
		try
			_ = std.json.from_json_simd( Doc, bytes )
			std.io.println( "accepted {} bytes", bytes.size( ) )
			failures = failures + 1
		catch( e as std.json.ParseError )
			_ = e
		endtry
	wend
	std.io.println( "failures {}", failures )
	return 0
endfunction
