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
	ELSEIF rhs < lhs THEN
		RETURN 1
	ENDIF
	RETURN 0
ENDOPERATOR

OPERATOR cmp( lhs, rhs ) PRECEDENCE 9 AS Int32
	RETURN lhs <=> rhs
ENDOPERATOR

' Terminates the program: a bug or a precondition violation, not an error
DECLARE FUNCTION PreconditionViolation INTRINSIC "trap" ( )

' Unicode, from utf8proc.  Names starting with __ can only be used in the
' prelude.  An offset outside units is a precondition violation, and so are
' units that are not valid UTF-8 where they are expected to be.
'
' Reads the code point that starts at offset into cp, and gives the number of
' units it has.  Units that are not valid UTF-8 give a negative number and
' leave cp unchanged
DECLARE FUNCTION __utf8proc_iterate INTRINSIC "utf8proc_iterate" ( units AS Char8[], offset AS Int64, cp AS CodePoint MUTABLE ) AS Int64
' Whether a grapheme ends between two code points.  state, initially 0, carries
' what is needed from one call to the next along a string
DECLARE FUNCTION __utf8proc_grapheme_break_stateful INTRINSIC "utf8proc_grapheme_break_stateful" ( first AS CodePoint, second AS CodePoint, state AS Int32 MUTABLE ) AS Boolean
' The units in normalization form C, with canonically equivalent text written
' the same way
DECLARE FUNCTION __utf8proc_NFC INTRINSIC "utf8proc_NFC" ( units AS Char8[] ) AS Char8[]
' Appends the UTF-8 units of cp
DECLARE FUNCTION __utf8proc_encode_char INTRINSIC "utf8proc_encode_char" ( cp AS CodePoint, units AS Char8[] MUTABLE )

' Whether an integer operation would overflow.  The operations themselves wrap
DECLARE FUNCTION AddOverflows INTRINSIC "add_overflows" ( lhs, rhs ) AS Boolean
DECLARE FUNCTION SubOverflows INTRINSIC "sub_overflows" ( lhs, rhs ) AS Boolean
DECLARE FUNCTION MulOverflows INTRINSIC "mul_overflows" ( lhs, rhs ) AS Boolean

' FOR loop support.  FOR i = first TO bound STEP increment runs while i has
' not reached bound, which is exclusive in both directions.  A negative
' increment counts down.  An increment of 0 is a precondition violation
FUNCTION WithinBoundary( counter, bound, increment ) AS Boolean
	IF increment = 0 THEN
		PreconditionViolation( )
	ENDIF
	IF increment < 0 THEN
		RETURN bound < counter
	ENDIF
	RETURN counter < bound
ENDFUNCTION

' TRUE when the next step would reach or pass bound:
'   counter < bound <= counter + increment counting up, or
'   counter + increment <= bound < counter counting down.
' It is computed from the distance to bound, so the counter is never stepped
' past bound and cannot overflow.  When the distance itself overflows, it is
' larger than any step
FUNCTION CrossesBoundary( counter, bound, increment ) AS Boolean
	IF SubOverflows( bound, counter ) THEN
		RETURN FALSE
	ENDIF
	IF increment < 0 THEN
		RETURN increment <= bound - counter
	ENDIF
	RETURN bound - counter <= increment
ENDFUNCTION
