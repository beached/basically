' EXPECT: exit 0
' Identifiers are case sensitive: these are all different.  So are keywords, which are lower case
function value( ) as Int64
	return 1
endfunction

function Value( ) as Int64
	return 2
endfunction

function Main( ) as Int32
	var count = 10
	var Count = 20
	var COUNT = 30
	if count + Count + COUNT <> 60 or value( ) <> 1 or Value( ) <> 2 then
		return 1
	endif
	return 0
endfunction
