' EXPECT: exit 0
' IS mixed with run time tests.  When IS decides the result, the branch not
' taken is not checked, and short circuiting never checks what it skips:
' x < 0.5 is only checked for floats
function Small( x, limit as Int32 = 1 ) as Boolean
	if x is Float64 and x < 0.5 then
		return true
	endif
	if not x is Float64 and limit > 0 and x & 1 = 0 then
		return true
	endif
	return false
endfunction

function Count( calls as Int32 mutable ) as Boolean
	calls = calls + 1
	return true
endfunction

function Main( ) as Int32
	if not Small( 0.25 ) or Small( 0.75 ) then
		return 1
	endif
	if not Small( 4u8, 1 ) or Small( 3u8, 1 ) or Small( 4u8, 0 ) then
		return 2
	endif
	var i = 0i32
	var calls = 0i32
	' The IS decides this is false, but Count( ) still runs first
	if Count( calls ) and i is Float64 then
		return 3
	endif
	if calls <> 1 then
		return 4
	endif
	return 0
endfunction
