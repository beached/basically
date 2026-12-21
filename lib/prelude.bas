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

' ----------------------------------------------------------------------------
' Text
' ----------------------------------------------------------------------------

' Three way comparison of UTF-8 units, which orders text by code point
FUNCTION __CompareUnits( lhs AS Char8[], rhs AS Char8[] ) AS Int32
	VAR n = 0
	WHILE n < lhs.Size( ) AND n < rhs.Size( )
		IF lhs[n] < rhs[n] THEN
			RETURN -1
		ELSEIF rhs[n] < lhs[n] THEN
			RETURN 1
		ENDIF
		n = n + 1
	WEND
	RETURN lhs.Size( ) <=> rhs.Size( )
ENDFUNCTION

' The text of a command line parameter.  Each unit that is not part of valid
' UTF-8 becomes U+FFFD, the replacement character
FUNCTION __DecodeLossy( units AS Char8[] ) AS String
	VAR result AS Char8[]
	VAR offset = 0
	WHILE offset < units.Size( )
		VAR value AS CodePoint
		VAR length = __utf8proc_iterate( units, offset, value )
		IF length < 1 THEN
			value = &HFFFD AS CodePoint
			length = 1
		ENDIF
		__utf8proc_encode_char( value, result )
		offset = offset + length
	WEND
	RETURN String( result )
ENDFUNCTION

' CodePoint( "a" ).  The string must hold exactly one code point
FUNCTION __CodePointOf( text AS String ) AS CodePoint
	VAR points = text.CodePoints( )
	IF points.Size( ) <> 1 THEN
		PreconditionViolation( )
	ENDIF
	RETURN points[0]
ENDFUNCTION

' A user-perceived character, a Unicode extended grapheme cluster.  Most are a
' single code point, for which rest is empty and owns no storage
CLASS Char
	PRIVATE VAR first AS CodePoint
	PRIVATE VAR rest AS CodePoint[]

	FUNCTION Char( )
	ENDFUNCTION

	FUNCTION Char( value AS CodePoint )
		first = value
	ENDFUNCTION

	' The string must hold exactly one Char
	FUNCTION Char( text AS String )
		IF text.Size( ) <> 1 THEN
			PreconditionViolation( )
		ENDIF
		VAR points = text.CodePoints( )
		first = points[0]
		points.Remove( 0 )
		rest = points
	ENDFUNCTION

	' For String, which makes sure that the code points are one Char
	FUNCTION __Append( value AS CodePoint )
		rest.Append( value )
	ENDFUNCTION

	FUNCTION CodePoints( ) AS CodePoint[]
		VAR result = { first }
		result.AppendAll( rest )
		RETURN result
	ENDFUNCTION

	FUNCTION CodeUnits( ) AS Char8[]
		VAR result AS Char8[]
		__utf8proc_encode_char( first, result )
		FOREACH value IN rest
			__utf8proc_encode_char( value, result )
		NEXT
		RETURN result
	ENDFUNCTION

	FUNCTION __Compare( other AS Char ) AS Int32
		VAR ascii = 128 AS CodePoint
		IF rest.IsEmpty( ) AND other.rest.IsEmpty( ) THEN
			IF first = other.first THEN
				RETURN 0
			ELSEIF first < ascii AND other.first < ascii THEN
				RETURN first <=> other.first
			ENDIF
		ENDIF
		RETURN __CompareUnits( __utf8proc_NFC( CodeUnits( ) ), __utf8proc_NFC( other.CodeUnits( ) ) )
	ENDFUNCTION

	OPERATOR AS String
		RETURN String( CodeUnits( ) )
	ENDOPERATOR
ENDCLASS

' Text, stored as valid UTF-8.  Its elements are Chars.
'
' The compiler makes the Strings of literals itself, as constants: units and
' ascii are the literal's, and the other members have their initializers' values.
' Those that are all ASCII are in read-only memory, so while ascii is TRUE no
' function that only reads a String can change its CACHE VARs
CLASS String
	PRIVATE VAR units AS Char8[]
	' When TRUE the units are all ASCII, without "\r\n", so each is a Char.  It
	' can be FALSE for such a string, which is then only slower
	PRIVATE VAR ascii = TRUE
	' The rest is only used when ascii is FALSE.  count is the number of Chars,
	' or -1 when it and starts are not known.  starts has the offset of every
	' 64th Char.  The cursor is a Char and its offset: that after the last one
	' used, so that going through the Chars in order does not search for them
	PRIVATE CACHE VAR count = -1
	PRIVATE CACHE VAR starts AS Int64[]
	PRIVATE CACHE VAR cursor = 0
	PRIVATE CACHE VAR cursorOffset = 0

	FUNCTION String( )
	ENDFUNCTION

	' Units that are not valid UTF-8 are a precondition violation
	FUNCTION String( units AS Char8[] )
		VAR offset = 0
		VAR previous AS CodePoint
		WHILE offset < units.Size( )
			VAR value AS CodePoint
			VAR length = __utf8proc_iterate( units, offset, value )
			IF length < 1 THEN
				PreconditionViolation( )
			ENDIF
			IF length > 1 OR ( previous = 13 AS CodePoint AND value = 10 AS CodePoint ) THEN
				ascii = FALSE
			ENDIF
			previous = value
			offset = offset + length
		WEND
		ME.units = units
	ENDFUNCTION

	' The number of Chars
	FUNCTION Size( ) AS Int64
		IF ascii THEN
			RETURN units.Size( )
		ENDIF
		FindChars( )
		RETURN count
	ENDFUNCTION

	FUNCTION CodeUnits( ) AS Char8[]
		RETURN units
	ENDFUNCTION

	FUNCTION CodePoints( ) AS CodePoint[]
		VAR result AS CodePoint[]
		VAR offset = 0
		WHILE offset < units.Size( )
			VAR value AS CodePoint
			offset = offset + __utf8proc_iterate( units, offset, value )
			result.Append( value )
		WEND
		RETURN result
	ENDFUNCTION

	FUNCTION Append( other AS String )
		IF NOT other.ascii THEN
			ascii = FALSE
		ELSEIF units.Size( ) > 0 AND other.units.Size( ) > 0 THEN
			' "\r\n" is one Char
			IF units[units.Size( ) - 1] = 13 AS Char8 AND other.units[0] = 10 AS Char8 THEN
				ascii = FALSE
			ENDIF
		ENDIF
		units.AppendAll( other.units )
		count = -1
	ENDFUNCTION

	FUNCTION Append( value AS Char )
		Append( value AS String )
	ENDFUNCTION

	OPERATOR []( index AS Int64 ) AS Char
		IF ascii THEN
			RETURN Char( ( units[index] AS UInt32 ) AS CodePoint )
		ENDIF
		VAR offset = StartOf( index )
		VAR stop = StopOf( offset )
		cursor = index + 1
		cursorOffset = stop
		VAR value AS CodePoint
		offset = offset + __utf8proc_iterate( units, offset, value )
		VAR result = Char( value )
		WHILE offset < stop
			offset = offset + __utf8proc_iterate( units, offset, value )
			result.__Append( value )
		WEND
		RETURN result
	ENDOPERATOR

	OPERATOR []=( index AS Int64, value AS Char )
		VAR start = StartOf( index )
		VAR stop = StopOf( start )
		VAR replacement = value.CodeUnits( )
		VAR last = units.Slice( stop, units.Size( ) - stop )
		units.Resize( start )
		units.AppendAll( replacement )
		units.AppendAll( last )
		' A new "\r" or "\n" could be part of "\r\n"
		IF replacement.Size( ) > 1 OR replacement[0] >= 128 AS Char8 OR replacement[0] = 13 AS Char8 OR replacement[0] = 10 AS Char8 THEN
			ascii = FALSE
		ENDIF
		count = -1
	ENDOPERATOR

	' Finds count and starts, when they are not known
	PRIVATE FUNCTION FindChars( )
		IF count >= 0 THEN
			RETURN
		ENDIF
		VAR found = 0
		VAR offset = 0
		starts.Clear( )
		WHILE offset < units.Size( )
			IF found % 64 = 0 THEN
				starts.Append( offset )
			ENDIF
			offset = StopOf( offset )
			found = found + 1
		WEND
		count = found
		cursor = 0
		cursorOffset = 0
	ENDFUNCTION

	' The offset of a Char's first unit
	PRIVATE FUNCTION StartOf( index AS Int64 ) AS Int64
		IF index < 0 OR index >= Size( ) THEN
			PreconditionViolation( )
		ENDIF
		IF ascii THEN
			RETURN index
		ENDIF
		VAR at = index - index % 64
		VAR offset = starts[index / 64]
		IF cursor > at AND cursor <= index THEN
			at = cursor
			offset = cursorOffset
		ENDIF
		WHILE at < index
			offset = StopOf( offset )
			at = at + 1
		WEND
		RETURN offset
	ENDFUNCTION

	' The offset after the Char that starts at offset
	PRIVATE FUNCTION StopOf( offset AS Int64 ) AS Int64
		IF ascii THEN
			RETURN offset + 1
		ENDIF
		VAR state = 0 AS Int32
		VAR previous AS CodePoint
		VAR stop = offset + __utf8proc_iterate( units, offset, previous )
		WHILE stop < units.Size( )
			VAR value AS CodePoint
			VAR length = __utf8proc_iterate( units, stop, value )
			IF __utf8proc_grapheme_break_stateful( previous, value, state ) THEN
				BREAK
			ENDIF
			previous = value
			stop = stop + length
		WEND
		RETURN stop
	ENDFUNCTION

	' The units with canonically equivalent text written the same way
	PRIVATE FUNCTION Normalized( ) AS Char8[]
		IF ascii THEN
			RETURN units
		ENDIF
		RETURN __utf8proc_NFC( units )
	ENDFUNCTION

	' Writes the text and a new line to a file, without copying it
	FUNCTION __WriteLine( file AS Int32 )
		VAR offset = 0
		' The new line is one more unit
		WHILE offset <= units.Size( )
			VAR written = __WriteUnits( file, units, offset )
			IF written < 1 THEN
				' TODO THROW, once it is supported
				RETURN
			ENDIF
			offset = offset + written
		WEND
	ENDFUNCTION

	FUNCTION __Compare( other AS String ) AS Int32
		IF ascii AND other.ascii THEN
			RETURN __CompareUnits( units, other.units )
		ENDIF
		RETURN __CompareUnits( Normalized( ), other.Normalized( ) )
	ENDFUNCTION
ENDCLASS

OPERATOR +( lhs AS String, rhs AS String ) PRECEDENCE 4 AS String
	VAR result = lhs
	result.Append( rhs )
	RETURN result
ENDOPERATOR

OPERATOR +( lhs AS String, rhs AS Char ) PRECEDENCE 4 AS String
	VAR result = lhs
	result.Append( rhs )
	RETURN result
ENDOPERATOR

OPERATOR <=>( lhs AS String, rhs AS String ) PRECEDENCE 9 AS Int32
	RETURN lhs.__Compare( rhs )
ENDOPERATOR

OPERATOR =( lhs AS String, rhs AS String ) PRECEDENCE 10 AS Boolean
	RETURN lhs.__Compare( rhs ) = 0
ENDOPERATOR

OPERATOR <>( lhs AS String, rhs AS String ) PRECEDENCE 10 AS Boolean
	RETURN lhs.__Compare( rhs ) <> 0
ENDOPERATOR

OPERATOR <( lhs AS String, rhs AS String ) PRECEDENCE 10 AS Boolean
	RETURN lhs.__Compare( rhs ) < 0
ENDOPERATOR

OPERATOR <=( lhs AS String, rhs AS String ) PRECEDENCE 10 AS Boolean
	RETURN lhs.__Compare( rhs ) <= 0
ENDOPERATOR

OPERATOR >( lhs AS String, rhs AS String ) PRECEDENCE 10 AS Boolean
	RETURN lhs.__Compare( rhs ) > 0
ENDOPERATOR

OPERATOR >=( lhs AS String, rhs AS String ) PRECEDENCE 10 AS Boolean
	RETURN lhs.__Compare( rhs ) >= 0
ENDOPERATOR

OPERATOR <=>( lhs AS Char, rhs AS Char ) PRECEDENCE 9 AS Int32
	RETURN lhs.__Compare( rhs )
ENDOPERATOR

OPERATOR =( lhs AS Char, rhs AS Char ) PRECEDENCE 10 AS Boolean
	RETURN lhs.__Compare( rhs ) = 0
ENDOPERATOR

OPERATOR <>( lhs AS Char, rhs AS Char ) PRECEDENCE 10 AS Boolean
	RETURN lhs.__Compare( rhs ) <> 0
ENDOPERATOR

OPERATOR <( lhs AS Char, rhs AS Char ) PRECEDENCE 10 AS Boolean
	RETURN lhs.__Compare( rhs ) < 0
ENDOPERATOR

OPERATOR <=( lhs AS Char, rhs AS Char ) PRECEDENCE 10 AS Boolean
	RETURN lhs.__Compare( rhs ) <= 0
ENDOPERATOR

OPERATOR >( lhs AS Char, rhs AS Char ) PRECEDENCE 10 AS Boolean
	RETURN lhs.__Compare( rhs ) > 0
ENDOPERATOR

OPERATOR >=( lhs AS Char, rhs AS Char ) PRECEDENCE 10 AS Boolean
	RETURN lhs.__Compare( rhs ) >= 0
ENDOPERATOR

' ----------------------------------------------------------------------------
' Input and output
' ----------------------------------------------------------------------------

' Writes the units from offset on, and then a new line, to a file, which is 1 for
' standard output.  Gives how many units it wrote, which can be only some of
' them, such as to a pipe, or a negative number when it failed
DECLARE FUNCTION __WriteUnits INTRINSIC "write_line" ( file AS Int32, units AS Char8[], offset AS Int64 ) AS Int64

' Writes text and a new line to standard output.  It is written directly, not
' kept in a buffer, so it is not lost if the program ends abruptly
FUNCTION Print( text AS String )
	text.__WriteLine( 1 )
ENDFUNCTION
