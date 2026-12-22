' EXPECT: error BREAK is not supported directly in a FOREACH over the pack args yet
' The body is copied for each argument, so BREAK would leave only one copy
function First( ...args ) as String
	var text = ""
	foreach value in args
		text = value as String
		break
	next
	return text
endfunction

function Main( args as String[] ) as Int32
	return First( 1, 2 ).Size( ) as Int32
endfunction
