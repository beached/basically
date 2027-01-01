' EXPECT: error pre and post cannot call foreign lib function 'CAbs'
declare function CAbs lib "c" alias "abs" ( x as Int32 ) as Int32

unsafe function WrapAbs( x as Int32 ) as Int32
	return CAbs( x )
endfunction

unsafe function CheckIt( x as Int32 ) as Int32
	pre( WrapAbs( x ) >= 0 )
	return x
endfunction

unsafe function Main( args as String[] ) as Int32
	return CheckIt( 1 )
endfunction
