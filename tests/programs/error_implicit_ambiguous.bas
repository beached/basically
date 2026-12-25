' EXPECT: error The call of Choose is ambiguous

class A
	var x = 0
	function A( n as Int64 )
		x = n
	endfunction
	implicit operator as Int64
		return x
	endoperator
	implicit operator as Float64
		return x as Float64
	endoperator
endclass

function Choose( v as Int64 ) as Int64
	return v
endfunction

function Choose( v as Float64 ) as Int64
	return 0
endfunction

function Main( ) as Int32
	var a = A( 5 )
	_ = Choose( a )
	return 0
endfunction
