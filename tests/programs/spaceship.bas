' EXPECT: exit 0
' <=> gives -1, 0 or 1
function Main( ) as Int32
	var a = 1i32
	var b = 2i32
	if ( a <=> b ) <> -1 then
		return 1
	endif
	if ( b <=> a ) <> 1 then
		return 2
	endif
	if ( a <=> a ) <> 0 then
		return 3
	endif
	if ( b cmp a ) <> 1 then
		return 4
	endif
	return 0
endfunction
