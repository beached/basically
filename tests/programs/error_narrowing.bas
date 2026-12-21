' EXPECT: error Only widening conversions are implicit
FUNCTION Main( args AS String[] ) AS Int32
	VAR big = Int64( 1 )
	RETURN big
ENDFUNCTION
