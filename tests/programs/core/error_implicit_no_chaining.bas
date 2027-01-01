' EXPECT: error needs C but has A

class A
	var x = 0
endclass

class B
	var x = 0
	implicit function B( a as A )
		x = a.x
	endfunction
endclass

class C
	var x = 0
	implicit function C( b as B )
		x = b.x
	endfunction
endclass

function TakeC( c as C ) as Int64
	return c.x
endfunction

function Main( ) as Int32
	var a = A( )
	_ = TakeC( a )
	return 0
endfunction
