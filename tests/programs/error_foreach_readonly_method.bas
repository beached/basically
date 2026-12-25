' EXPECT: error READONLY FOREACH element v cannot be mutated
class Box
	var n = 0
	function bump( )
		n += 1
	endfunction
endclass

function Main( ) as Int32
	var items = { Box( ), Box( ) }
	foreach readonly v in items
		v.bump( )
	next
	return 0
endfunction
