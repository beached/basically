' EXPECT: exit 0
' OUTPUT: same: 1200

' A promise_valid_data String is the same as a checked one
function Check( piece as String, checked as Int64 mutable )
	var text = ""
	for i = 0 to 100
		readonly var units = text.code_units( )
		readonly var bytes = text as Byte[]
		readonly var from_units = String( units, std.optimization.promise_valid_data )
		readonly var from_bytes = String( bytes, std.optimization.promise_valid_data )
		if from_units <> text or from_bytes <> text or from_units.size( ) <> text.size( ) or from_bytes.size( ) <> text.size( ) then
			precondition_violation( std.format( "different at {}", i ) )
		endif
		checked += 2
		if i % 7 = 0 then
			text += piece
		else
			text += "a"
		endif
	next
endfunction

function Main( )
	var checked = 0
	Check( "a", checked )
	Check( "\r\n", checked )
	Check( "\r", checked )
	Check( "\n", checked )
	Check( "\xC3\xA9", checked )
	Check( "\xE6\x97\xA5", checked )
	std.io.println( "same: {}", checked )
endfunction
