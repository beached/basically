' EXPECT: exit 0
' Arrays are values: copies are independent, parameters act as copies unless
' MUTABLE, and arrays can be returned, assigned and held by classes
class Bag
	var items as Int64[]
	function Add( v as Int64 )
		items.Append( v )
	endfunction
	function Count( ) as Int64
		return items.Size( )
	endfunction
endclass

function AppendAndCount( xs as Int64[] ) as Int64
	xs.Append( 0 )
	return xs.Size( )
endfunction

function AppendTo( xs as Int64[] mutable, v as Int64 )
	xs.Append( v )
endfunction

function SetFirst( x as Int64 mutable )
	x = 42
endfunction

function Squares( n as Int64 ) as Int64[]
	var result as Int64[]
	for i = 0 to n
		result.Append( i * i )
	next
	return result
endfunction

function Main( args as String[] ) as Int32
	var a = {1, 2, 3}
	var b = a
	b[0] = 10
	b.Append( 4 )
	if a[0] <> 1 or a.Size( ) <> 3 or b[0] <> 10 then
		return 1
	endif
	if AppendAndCount( a ) <> 4 or a.Size( ) <> 3 then
		return 2
	endif
	AppendTo( a, 5 )
	SetFirst( a[1] )
	if a.Size( ) <> 4 or a[3] <> 5 or a[1] <> 42 then
		return 3
	endif
	var sq = Squares( 5 )
	if sq.Size( ) <> 5 or sq[4] <> 16 or Squares( 3 )[2] <> 4 then
		return 4
	endif
	a = sq
	a = a
	sq[0] = 7
	if a[0] <> 0 or a.Size( ) <> 5 then
		return 5
	endif
	var bag as Bag
	bag.Add( 1 )
	var other = bag
	other.Add( 2 )
	if bag.Count( ) <> 1 or other.Count( ) <> 2 or other.items[1] <> 2 then
		return 6
	endif
	other = bag
	if other.Count( ) <> 1 then
		return 7
	endif
	return 0
endfunction
