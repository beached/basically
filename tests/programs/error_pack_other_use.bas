' EXPECT: error The pack args can only be used by FOREACH and Size( )
function Inner( ...args ) as Int64
	return args.Size( )
endfunction

function Outer( ...args ) as Int64
	return Inner( args )
endfunction

function Main( args as String[] ) as Int32
	return Outer( 1, 2 ) as Int32
endfunction
