' EXPECT: error For the conversion from Celsius to Kelvin, CLASS Celsius has OPERATOR AS Kelvin and CLASS Kelvin has a constructor taking a Celsius.  Declare it once
CLASS Kelvin
	VAR degrees = 0.0
	FUNCTION Kelvin( )
	ENDFUNCTION
	FUNCTION Kelvin( c AS Celsius )
		degrees = c.degrees + 273.15
	ENDFUNCTION
ENDCLASS

CLASS Celsius
	VAR degrees = 0.0
	OPERATOR AS Kelvin
		VAR k AS Kelvin
		k.degrees = degrees + 273.15
		RETURN k
	ENDOPERATOR
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR c AS Celsius
	VAR k = c AS Kelvin
	RETURN 0
ENDFUNCTION
