' EXPECT: exit 0
' OUTPUT: failures 0
' OUTPUT: pairs 0
' OUTPUT: integers 0
import std.json

' from_json, which reads from an index, gives what a Reader does, whatever falls on a block or window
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
		var reader = std.json.Reader( std.as_bytes( text ) )
		var value = std.json.auto.parse( Doc, reader )
		reader.finish( )
		return std.json.to_json( value )
	catch( e as std.json.ParseError )
		_ = e
		return "error"
	endtry
endfunction

function indexed( readonly text as String ) as String
	try
		return std.json.to_json( std.json.from_json( Doc, text ) )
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

class Pairs
	var pairs as Float64[const 2][]
	var triple as Int64[const 3]
endclass

function pairs_plain( readonly text as String ) as String
	try
		var reader = std.json.Reader( std.as_bytes( text ) )
		var value = std.json.auto.parse( Pairs, reader )
		reader.finish( )
		return std.json.to_json( value )
	catch( e as std.json.ParseError )
		_ = e
		return "error"
	endtry
endfunction

function pairs_indexed( readonly text as String ) as String
	try
		return std.json.to_json( std.json.from_json( Pairs, text ) )
	catch( e as std.json.ParseError )
		_ = e
		return "error"
	endtry
endfunction

' Arrays of a fixed size are read from their entries together
function pairs( ) as Int64
	var texts as String[]
	foreach point in { "[1,2]", "[ 1.5 , -2e3 ]", "[1]", "[1,2,3]", "[]", "[1,]", "[,1]", "[1 2]", "[1,2", "[1,2}", "{1,2]", "[1x,2]", "[1,2x]", "[1,\"2\"]", "[[1],2]", "[01,2]", "[1,2]x", "null", "5" }
		texts.append( "{\"pairs\":[" + point + ",[3,4]],\"triple\":[1,2,3]}" )
		texts.append( "{\"pairs\":[[3,4]," + point + "],\"triple\":" + point + "}" )
	next
	var pad = ""
	for n = 0 to 140
		pad = pad + " "
		texts.append( "{" + pad + "\"pairs\":[[1,2],[3,4],[5,6]],\"triple\":[7,8,9]}" )
	next
	var failures = 0
	foreach text in texts
		if pairs_plain( text ) <> pairs_indexed( text ) then
			failures += 1
			std.io.println( "differ: {} {} {}", text, pairs_plain( text ), pairs_indexed( text ) )
		endif
	next
	return failures
endfunction

class Numbers
	var signed as Int64[]
	var unsigned as UInt64[]
endclass

' An integer is read from where the entry after it says it ends
function integers( ) as Int64
	var texts as String[]
	var digits = ""
	for length = 1 to 22
		digits = digits + std.format( "{}", length % 10 )
		foreach text in { digits, "-" + digits, "0" + digits, digits + "x", "x" + digits, digits + ".5", digits + " ", digits + "e1", "-", "0", "-0", "+1" }
			texts.append( "{\"signed\":[" + text + "],\"unsigned\":[]}" )
			texts.append( "{\"unsigned\":[" + text + ",1],\"signed\":[5," + text + "]}" )
		next
	next
	var failures = 0
	foreach text in texts
		var a = "error"
		var b = "error"
		try
			var reader = std.json.Reader( std.as_bytes( text ) )
			var value = std.json.auto.parse( Numbers, reader )
			reader.finish( )
			a = std.json.to_json( value )
		catch( e as std.json.ParseError )
			_ = e
		endtry
		try
			b = std.json.to_json( std.json.from_json( Numbers, text ) )
		catch( e as std.json.ParseError )
			_ = e
		endtry
		if a <> b then
			failures += 1
			if failures < 5 then
				std.io.println( "differ: {} {} {}", text, a, b )
			endif
		endif
	next
	return failures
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
			_ = std.json.from_json( Doc, bytes )
			std.io.println( "accepted {} bytes", bytes.size( ) )
			failures = failures + 1
		catch( e as std.json.ParseError )
			_ = e
		endtry
	wend
	std.io.println( "failures {}", failures )
	std.io.println( "pairs {}", pairs( ) )
	std.io.println( "integers {}", integers( ) )
	return 0
endfunction
