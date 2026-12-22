' EXPECT: error CATCH( e ) without a type would be an Any, which is not supported yet
function Main( args as String[] ) as Int32
	try
		throw 1
	catch( e )
	endtry
	return 0
endfunction
