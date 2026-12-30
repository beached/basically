' EXPECT: exit 0
' 100 - (-100) overflows an Int8, but the loop still runs from -100 to 99, and
' with a step of 50 visits -100, -50, 0 and 50
function Main( ) as Int32
	var count = 0i32
	for i = -100i8 to 100
		count = count + 1
	next
	if count <> 200 then
		return 1
	endif
	var total = 0i32
	for i = -100i8 to 100 step 50
		total = total + Int32( i )
	next
	if total <> -100 then
		return 2
	endif
	return 0
endfunction
