' EXPECT: error There is no conversion from Byte to Int32.  Write a FUNCTION for it
FUNCTION Main( args AS String[] ) AS Int32
	VAR b = 1 AS UInt8 AS Byte
	RETURN b AS Int32
ENDFUNCTION
