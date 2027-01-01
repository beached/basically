' EXPECT: error An operator cannot have a $ in its name
operator <$>( x as Int64, y as Int64 ) as Int64
	return x + y
endoperator

function Main( ) as Int32
	return 0
endfunction
