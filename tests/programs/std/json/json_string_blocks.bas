' EXPECT: exit 0
' OUTPUT: round trips 0
' OUTPUT: skipped 0
' OUTPUT: refused 0
' Strings are looked through 16 bytes at a time for what has to be escaped, so
' each special byte is put at every place in strings of each length, and read
' both as a member and as one that is skipped
' Only what is read is checked to be UTF-8, so a byte that no UTF-8 has is put
' in a member
import std.json

class Holder
	var text = ""
endclass

class Other
	var x = 0
endclass

function Escaped( readonly unit as String ) as String
	if unit = "\"" then
		return "\\\""
	elseif unit = "\\" then
		return "\\\\"
	elseif unit = "\n" then
		return "\\n"
	endif
	return unit
endfunction

function Refused( readonly bytes as Byte[] ) as Boolean
	try
		_ = std.json.from_json( Holder, bytes )
	catch( e as std.json.ParseError )
		return e.reason = std.json.ParseReason.invalid_string
	endtry
	return false
endfunction

function Main( ) as Int32
	var wrong = 0
	var lost = 0
	var accepted = 0
	var specials = { "\"", "\\", "\n", "é", "本" }
	for length = 0 to 40
		for at = 0 to length + 1
			foreach special in specials
				var value = ""
				var json = ""
				for n = 0 to length + 1
					if n = at then
						value.append( special )
						json.append( Escaped( special ) )
					elseif n < length then
						value.append( "a" )
						json.append( "a" )
					endif
				next
				var holder as Holder
				holder.text = value
				var text = std.json.to_json( holder )
				if text <> "{\"text\":\"" + json + "\"}" or std.json.from_json( Holder, text ).text <> value then
					wrong = wrong + 1
				endif
				var skipped = "{\"skip\":\"" + json + "\",\"x\":7}"
				if std.json.from_json( Other, skipped ).x <> 7 then
					lost = lost + 1
				endif
			next
			' A byte that no UTF-8 has is refused in a string that is read, with
			' and without an escape after it
			foreach bad in { 255u8 }
				foreach tail in { "", "\\n" }
					var bytes = Byte[0]
					var start = "{\"text\":\""
					bytes.append_all( start as Byte[] )
					for n = 0 to length + 1
						if n = at then
							bytes.append( bad as Byte )
						elseif n < length then
							bytes.append( 97u8 as Byte )
						endif
					next
					bytes.append_all( tail as Byte[] )
					var stop = "\"}"
					bytes.append_all( stop as Byte[] )
					if not Refused( bytes ) then
						accepted = accepted + 1
					endif
				next
			next
		next
	next
	std.io.println( "round trips {}", wrong )
	std.io.println( "skipped {}", lost )
	std.io.println( "refused {}", accepted )
	return 0
endfunction
