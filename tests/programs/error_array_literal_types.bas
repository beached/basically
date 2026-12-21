' EXPECT: error The elements of an array literal must have one type after widening, not Int64 and Float64
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = {1, 2.5}
	RETURN 0
ENDFUNCTION
