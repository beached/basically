' This is a comment
REM comment again

FUNCTION foo( i AS Int32, x AS Int32 ) AS Int64
	VAR e = i ** x
	RETURN e + i + x * -42
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR x = 2
	WHILE x > 0
		x = x - 1
	WEND
	VAR result = x
	FOR n = 0 TO 9
		result = foo( 2, 3 ) * result
	NEXT
	VAR n = 0
	WHILE n < 9
		result = foo( 2, 3 ) * result
		n = n + 1
	WEND
	RETURN ( result + x * foo( 1, 2 ) * 2 ) AS Int32
ENDFUNCTION
