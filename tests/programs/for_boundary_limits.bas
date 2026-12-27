' EXPECT: exit 0
function Main( ) as Int32
	var count = 0i32
	' The threshold bound - step lies outside the counter type.
	for i = -128i8 to -127 step 2
		count = count + 1
	next
	for i = 127i8 to 126 step -2
		count = count + 1
	next
	for i = 0u8 to 1 step 255
		count = count + 1
	next
	if count <> 3 then
		return 1
	endif
	' The most negative step cannot be negated in the counter type.
	for i = 127i8 to -128 step -128
		count = count + 1
	next
	if count <> 5 then
		return 2
	endif
	' NEXT must stop even if the new bound is far behind the counter.
	var limit = 127i8
	for i = 126i8 to limit step 2
		limit = -128i8
		count = count + 1
	next
	if count <> 6 then
		return 3
	endif
	return 0
endfunction
