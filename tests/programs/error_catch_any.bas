' EXPECT: error An Any can only be thrown again with throw, tested with is, or be the value of a switch whose CASEs are types
function Main( args as String[] ) as Int32
	try
		throw 1
	catch( e )
		var kept = e
	endtry
	return 0
endfunction
