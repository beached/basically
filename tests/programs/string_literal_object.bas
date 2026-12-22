' EXPECT: exit 0
' OUTPUT: direct
' A literal is a constant, but still acts as a new String each time it is used
function Ends( text as String mutable ) as Int64
	return text.Size( )
endfunction

' Changes its own copy
function Louder( text as String ) as String
	text.Append( "!" )
	return text
endfunction

function Main( args as String[] ) as Int32
	for n = 0 to 3
		' Changes a String that is then gone
		"abc".Append( "x" )
		( "abc" ).Append( "x" )
		if "abc" <> "ab" + "c" or "abc".Size( ) <> 3 or "abc"[2] <> Char( "c" ) then
			return 1
		endif
		if Louder( "abc" ) <> "abc!" or Louder( "é" ) <> "é!" then
			return 2
		endif
		' Reading these fills in what they remember of their Chars
		if "né€".Size( ) <> 3 or "né€"[2] <> Char( "€" ) or "\r\n".Size( ) <> 1 then
			return 3
		endif
	next
	var count = 0
	foreach c in "abé"
		count = count + 1
	next
	foreach c in "abc"
		c = Char( "z" )
		count = count + 1
	next
	if count <> 6 then
		return 4
	endif
	std.io.PrintLn( "direct" )
	return 0
endfunction
