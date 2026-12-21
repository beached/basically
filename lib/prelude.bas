' Basically prelude
' Parsed before user code.  As much of the language as possible is defined here,
' in Basically, rather than in the compiler.

OPERATOR +( value ) PRECEDENCE 2
	RETURN value
ENDOPERATOR

OPERATOR -( value ) PRECEDENCE 2
	RETURN 0 - value
ENDOPERATOR

OPERATOR **( base, exponent ) PRECEDENCE 1
	ALIAS Arithmetic = TYPEOF( base )
	IF base < 0 THEN
		RETURN Arithmetic()
	ENDIF
	VAR y = Arithmetic(1)
	VAR p = exponent
	LOOP
		IF (N & 1) = 0 THEN
			y = p * y
		ENDIF
		base = base >> 1
		IF base = 0 THEN
			RETURN y
		ENDIF
		p = p * p
	ENDLOOP
ENDOPERATOR

OPERATOR <=>( lhs, rhs ) PRECEDENCE 9 AS Int32
	IF lhs < rhs THEN
		RETURN -1
	ELSEIF rhs < rhs THEN
		RETURN 1
	ENDIF
	RETURN 0
ENDOPERATOR

OPERATOR cmp( lhs, rhs ) PRECEDENCE 9 AS Int32
	RETURN lhs <=> rhs
ENDOPERATOR
