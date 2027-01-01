' EXPECT: exit 1
' 250 + 10 would wrap a UInt8.  The counter is never stepped past the bound
function Main( ) as Int32
	var count = 0i32
	for i = 250u8 to 255 step 10
		count = count + 1
	next
	return count
endfunction
