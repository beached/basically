' EXPECT: exit 0
' OUTPUT: 4 43 4 3
' OUTPUT: 3 3 2
' OUTPUT: 2 3
' A READONLY parameter cannot be changed.  A copy of it can be, and a plain
' parameter that is changed is still the function's own copy
function Plain( values as Int64[] ) as Int64
	values.append( 4 )
	return values.size( )
endfunction

function Copies( readonly values as Int64[] ) as Int64
	var local = values
	local.append( 4 )
	return local.size( ) * 10 + values.size( )
endfunction

' The last use of values, so local can take it over
function LastUse( readonly values as Int64[] ) as Int64
	var local = values
	local.append( 4 )
	return local.size( )
endfunction

function Generic( readonly values ) as Int64
	return values.size( )
endfunction

function Packed( readonly ...values as Int64 ) as Int64
	var total = 0
	foreach value in values
		total += value
	next
	return total
endfunction

function Main( ) as Int32
	var a = { 1, 2, 3 } as Int64[]
	var next_value = function( readonly v as Int64 ) v + 1
	std.io.dumpln( " ", Plain( a ), Copies( a ), LastUse( a ), a.size( ) )
	std.io.dumpln( " ", Generic( a ), Packed( 1, 2 ), next_value( 1 ) )
	std.io.dumpln( " ", LastUse( { 1 } as Int64[] ), a.size( ) )
	return 0
endfunction
