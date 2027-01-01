' EXPECT: exit 0
' OUTPUT: done
' Strings with escapes, of lengths that are kept in a String and on the heap,
' decode the same from both readers
import std.json

class Holder
	var text = ""
	var after = 0
endclass

function Check( readonly json as String, readonly wanted as String )
	var bytes = std.as_bytes( json )
	var reader = std.json.Reader( bytes )
	var slow = reader.read_string( )
	var fast = std.json.from_json( String, json )
	if slow <> wanted or fast <> wanted or fast.size( ) <> wanted.size( ) then
		std.io.println( "failed: {} gave {} and {}, not {}", json, slow, fast, wanted )
	endif
endfunction

function Fails( readonly json as String )
	try
		_ = std.json.from_json( String, json )
		std.io.println( "failed: {} was read", json )
	catch( e as std.json.ParseError )
		_ = e
	endtry
endfunction

function Main( ) as Int32
	' Every length from a few units to well past what a String holds in itself,
	' with the escape at the end, so that the decoded text is on either side of it
	var wanted = ""
	var json = ""
	for _ = 0 to 60
		Check( "\"" + json + R"(\n")", wanted + "\n" )
		Check( R"("\")" + json + "\"", "\"" + wanted )
		wanted = wanted + "a"
		json = json + "a"
	next
	Check( R"("\u0041\u00e9\u20ac\ud83d\ude00")", "Aé€😀" )
	Check( R"("é text with é long enough to be on the heap\t\u00e9")", "é text with é long enough to be on the heap\té" )
	Check( R"("\u0041\u0042\u0043\u0044\u0045\u0046\u0047")", "ABCDEFG" )
	Check( R"("line one\r\nline two, which is long")", "line one\r\nline two, which is long" )

	var pretty = std.json.from_json( Holder, R"({
  "text" : "a\\b and more text than fits"   
 , "after": 7
})" )
	if pretty.text <> "a\\b and more text than fits" or pretty.after <> 7 then
		std.io.println( "failed: {} {}", pretty.text, pretty.after )
	endif
	var last = std.json.from_json( Holder, R"({"after":7,"text":"ends with a quote: \""
})" )
	if last.text <> "ends with a quote: \"" then
		std.io.println( "failed: {}", last.text )
	endif

	Fails( R"("a long enough string with a bad escape \q here")" )
	Fails( R"("a long enough string with half a pair \ud83d here")" )
	Fails( "\"a long enough string with a control character \\n \u0001\"" )
	Fails( R"("a long enough string that never ends \n)" )
	Fails( R"("a long enough string that never ends \")" )
	Fails( R"("short \u12")" )
	std.io.println( "done" )
	return 0
endfunction
