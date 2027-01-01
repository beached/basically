' EXPECT: exit 0
' OUTPUT: 45 1
' OUTPUT: true false
' OUTPUT: true
' OUTPUT: 7

' likely and unlikely give their condition, wherever a Boolean goes

function count_to( size as Int64 ) as Int64
	pre( std.optimization.likely( size >= 0 ), "size is negative" )
	var total = 0
	var at = 0
	while std.optimization.likely( at < size )
		if std.optimization.unlikely( at = size ) then
			return -1
		endif
		total = total + at
		at = at + 1
	wend
	return total
endfunction

function small( x as Int64 ) as Int64
	if x > 100 and std.optimization.unlikely( x > 0 ) then
		return 0
	endif
	return 1
endfunction

function Main( ) as Int32
	const yes = std.optimization.likely( 1 < 2 )
	std.io.println( "{} {}", count_to( 10 ), small( 5 ) )
	std.io.println( "{} {}", std.optimization.unlikely( true ), std.optimization.likely( false ) )
	std.io.println( yes )
	var n = 0
	for i = 0 to 7
		if std.optimization.likely( i >= 0 ) then
			n = n + 1
		endif
	next
	std.io.println( n )
	return 0
endfunction
