' EXPECT: error Unknown INTRINSIC "frobnicate" of Frob
DECLARE FUNCTION Frob INTRINSIC "frobnicate" ( a AS Int32 ) AS Int32

FUNCTION Main( args AS String[] ) AS Int32
	RETURN Frob( 1 )
ENDFUNCTION
