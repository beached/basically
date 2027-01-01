' EXPECT: error In class Person: the member variable name is a std.String, which C does not have.  class Person is layout c, so its member variables can only be numbers, Booleans, Char8s, Bytes, Handles, layout c classes and fixed arrays of them
class Person layout c
	var age = 0
	var name as String
endclass

function Main( args as String[] ) as Int32
	return 0
endfunction
