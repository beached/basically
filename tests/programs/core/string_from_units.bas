' EXPECT: exit 0
' OUTPUT: checked 25050

' Text is checked 32 units at a time while it is ASCII, so each thing that is
' not is put at every position in and around those blocks

' length units of "a", with the units of piece from at on
function Units( length as Int64, piece as Byte[], at as Int64 ) as Byte[]
	var units = Byte[length]
	for i = 0 to length
		units[i] = 97u8 as Byte
	next
	for i = 0 to piece.size( )
		units[at + i] = piece[i]
	next
	return units
endfunction

' chars is how many fewer Chars the text has than units, or -1 when it is not
' UTF-8
function Check( piece as Byte[], fewer as Int64, checked as Int64 mutable )
	for length = 1 to 101
		for at = 0 to length - piece.size( ) + 1
			readonly var bytes = Units( length, piece, at )
			readonly var text = std.try_decode_utf8( bytes )
			if fewer < 0 then
				if text.has_value( ) then
					precondition_violation( std.format( "accepted at {} of {}", at, length ) )
				endif
			else
				if not text.has_value( ) then
					precondition_violation( std.format( "refused at {} of {}", at, length ) )
				endif
				readonly var found = text.value( )
				if found.size( ) <> length - fewer or ( found as Byte[] ).size( ) <> length then
					precondition_violation( std.format( "size {} at {} of {}", found.size( ), at, length ) )
				endif
			endif
			checked += 1
		next
	next
endfunction

function Bytes( values ) as Byte[]
	var units = Byte[values.size( )]
	for i = 0 to values.size( )
		units[i] = values[i] as UInt8 as Byte
	next
	return units
endfunction

function Main( )
	var checked = 0
	Check( Bytes( {13, 10} ), 1, checked )
	Check( Bytes( {195, 169} ), 1, checked )
	Check( Bytes( {13} ), 0, checked )
	Check( Bytes( {255} ), -1, checked )
	Check( Bytes( {195} ), -1, checked )
	std.io.println( "checked {}", checked )
endfunction
