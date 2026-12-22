' EXPECT: exit 0
' The methods that change an array's size and order
function Same( a as Int64[], b as Int64[] ) as Boolean
	if a.Size( ) <> b.Size( ) then
		return false
	endif
	for i = 0 to a.Size( )
		if a[i] <> b[i] then
			return false
		endif
	next
	return true
endfunction

function Main( args as String[] ) as Int32
	var a = {1, 2, 3}
	a.Append( 4 )
	if not Same( a, {1, 2, 3, 4} ) then
		return 1
	endif
	' Appending an element of the array itself, while it grows
	for i = 0 to 100
		a.Append( a[0] )
	next
	if a.Size( ) <> 104 or a[103] <> 1 then
		return 2
	endif
	a.Resize( 2 )
	a.AppendAll( a )
	if not Same( a, {1, 2, 1, 2} ) then
		return 3
	endif
	a.Insert( 0, 9 )
	a.Insert( 5, 8 )
	a.Insert( 2, 7 )
	if not Same( a, {9, 1, 7, 2, 1, 2, 8} ) then
		return 4
	endif
	a.Remove( 0 )
	a.Remove( 2, 3 )
	if not Same( a, {1, 7, 8} ) then
		return 5
	endif
	if a.Pop( ) <> 8 or a.Size( ) <> 2 then
		return 6
	endif
	a.Resize( 4 )
	if not Same( a, {1, 7, 0, 0} ) then
		return 7
	endif
	a.Reverse( )
	if not Same( a, {0, 0, 7, 1} ) then
		return 8
	endif
	var s = a.Slice( 1, 2 )
	if not Same( s, {0, 7} ) then
		return 9
	endif
	a.Fill( 5 )
	if not Same( a, {5, 5, 5, 5} ) then
		return 10
	endif
	a.Reserve( 1000 )
	a.Clear( )
	if not a.IsEmpty( ) then
		return 11
	endif
	a.Append( 3 )
	if not Same( a, {3} ) or not Same( a.Slice( 1, 0 ), Int64[0] ) then
		return 12
	endif
	return 0
endfunction
