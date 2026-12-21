' Basically prelude
' Parsed before user code.  As much of the language as possible is defined here,
' in Basically, rather than in the compiler.

OPERATOR +( value ) PRECEDENCE 2
	RETURN value
ENDOPERATOR

OPERATOR -( value ) PRECEDENCE 2
	RETURN 0 - value
ENDOPERATOR

' Integer exponentiation by squaring.  A negative exponent gives 0
OPERATOR **( base, exponent ) PRECEDENCE 1
	ALIAS Arithmetic = TYPEOF( base )
	IF exponent < 0 THEN
		RETURN Arithmetic()
	ENDIF
	VAR result = Arithmetic( 1 )
	VAR power = base
	VAR remaining = exponent
	LOOP
		IF ( remaining & 1 ) = 1 THEN
			result = result * power
		ENDIF
		remaining = remaining >> 1
		IF remaining = 0 THEN
			RETURN result
		ENDIF
		power = power * power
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

' FOR loop support.  FOR i = first TO bound STEP increment runs while i has
' not reached bound, which is exclusive in both directions.  A negative
' increment counts down.  An increment of 0 is a precondition violation
FUNCTION WithinBoundary( counter, bound, increment ) AS Boolean
	IF increment < 0 THEN
		RETURN bound < counter
	ENDIF
	RETURN counter < bound
ENDFUNCTION

' TRUE when the next step would reach or pass bound:
'   counter < bound <= counter + increment counting up, or
'   counter + increment <= bound < counter counting down.
' It is computed from the distance to bound, so the counter is never stepped
' past bound and cannot overflow
FUNCTION CrossesBoundary( counter, bound, increment ) AS Boolean
	IF increment < 0 THEN
		RETURN increment <= bound - counter
	ENDIF
	RETURN bound - counter <= increment
ENDFUNCTION
