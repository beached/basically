' EXPECT: error An argument ...expression has to use the pack args
function Twice( value as Int64 ) as Int64
	return value * 2
endfunction

function Outer( ...args ) as Int64
	return Twice( ...Twice( 1 ) )
endfunction

function Main( ) as Int32
	return Outer( 2 ) as Int32
endfunction
