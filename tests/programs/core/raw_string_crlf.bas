' EXPECT: exit 0
' A raw string literal keeps the CR of a CRLF.  .gitattributes keeps this
' file's bytes as they are
function Main( ) as Int32
	var text = R"(a
b)"
	if text <> "a\r\nb" then
		return 1
	endif
	return 0
endfunction
