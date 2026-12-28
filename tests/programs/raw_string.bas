' EXPECT: exit 0
' OUTPUT: C:\new\table
' OUTPUT: ends with )" but not here
' OUTPUT: 1\n2
' Raw string literals, R"tag(text)tag", have their text as written
const query = R"sql(select "name" from users)sql"
const joined = R"(a\b)" + "\t" + R"c++(c)c++"

function Same( text as String, expected as String ) as Boolean
	return text = expected
endfunction

function Main( ) as Int32
	std.io.println( R"(C:\new\table)" )
	std.io.println( R"x(ends with )" but not here)x" )
	std.io.println( R"({}\n{})", 1, 2 )
	if R"()" <> "" or R"tag()tag" <> "" then
		return 1
	endif
	if R"(\n\q\)" <> "\\n\\q\\" then
		return 2
	endif
	if query <> "select \"name\" from users" then
		return 3
	endif
	if joined <> "a\\b\tc" then
		return 4
	endif
	var block = R"(
  first
	second
)"
	if block <> "\n  first\n\tsecond\n" then
		return 5
	endif
	if not Same( R"(\n)", "\\n" ) or not Same( "\n", "\u000A" ) then
		return 6
	endif
	if R"0123456789abcdef(x)0123456789abcdef" <> "x" then
		return 7
	endif
	var R = 1
	if R <> 1 then
		return 8
	endif
	return 0
endfunction
