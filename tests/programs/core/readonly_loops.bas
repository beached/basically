' EXPECT: exit 0
' FOR READONLY and FOREACH READONLY prevent mutating the loop variable inside the body

alias refl = std.refl

class Counter
	var n = 0
	function Counter( v as Int64 )
		n = v
	endfunction
	function value( ) as Int64
		return n
	endfunction
endclass

function Main( ) as Int32
	' FOR READONLY with default step and custom step
	var sum = 0
	for readonly i = 0 to 5
		if not refl.is_readonly( i ) then
			return 1
		endif
		sum += i
	next
	if sum <> 10 then
		return 2
	endif

	var rev = 0
	for readonly i = 10 to 0 step -2
		rev += i
	next
	if rev <> 30 then
		return 3
	endif

	' FOREACH READONLY over a mutable array
	var nums = { 1, 2, 3, 4 }
	var total = 0
	foreach readonly v in nums
		if not refl.is_readonly( v ) then
			return 4
		endif
		total += v
	next
	if total <> 10 then
		return 5
	endif

	' Regular FOREACH over a mutable array is not readonly
	foreach v in nums
		if refl.is_readonly( v ) then
			return 6
		endif
		v += 10
	next
	if nums[0] <> 11 or nums[3] <> 14 then
		return 7
	endif

	' FOREACH READONLY over class objects calling non-mutating method
	var counters = { Counter( 3 ), Counter( 7 ) }
	var csum = 0
	foreach readonly c in counters
		csum += c.value( )
	next
	if csum <> 10 then
		return 8
	endif

	return 0
endfunction
