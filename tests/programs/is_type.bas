' EXPECT: exit 0
' A condition that depends only on types discards the branch not taken without
' checking it.  Bits uses & and >>, which floats do not have, only for
' integers
function Bits( value )
	if value is Float32 or value is Float64 then
		return -1i32
	elseif not value is Int8 then
		var count = 0i32
		var rest = value
		while rest <> 0
			count = count + ( rest & 1 ) as Int32
			rest = rest >> 1
		wend
		return count
	endif
	return 8i32
endfunction

function Main( ) as Int32
	if Bits( 7u32 ) <> 3 or Bits( 2.5 ) <> -1 or Bits( 1i8 ) <> 8 then
		return 1
	endif
	var x = 1i32
	if x is Int64 then
		return 2
	endif
	if not x is Int32 then
		return 3
	endif
	return 0
endfunction
