' EXPECT: exit 0
' FLAGS: --no-check-std-post
' OUTPUT: stepped through 4096

' A broken promise_valid_data promise gives wrong Chars, but the text is still
' stepped through to its end, and nothing outside it is read
function Main( )
	' Every order of: a letter, a lone lead byte, lone lead bytes of longer
	' sequences, a lone continuation byte, and a byte that is in no UTF-8
	var kinds = Byte[6]
	kinds[0] = 97u8 as Byte
	kinds[1] = 195u8 as Byte
	kinds[2] = 230u8 as Byte
	kinds[3] = 240u8 as Byte
	kinds[4] = 169u8 as Byte
	kinds[5] = 255u8 as Byte
	var done = 0
	for n = 0 to 4096
		' Long enough for the offsets of the Chars to be kept
		var bytes = Byte[80]
		var rest = n
		for i = 0 to bytes.size( )
			if i % 5 = 0 then
				rest = n
			endif
			bytes[i] = kinds[rest % 6]
			rest = rest / 6
		next
		var text = String( bytes, std.optimization.promise_valid_data )
		readonly var count = text.size( )
		if count < 1 or count > bytes.size( ) then
			precondition_violation( std.format( "{} Chars in {}", count, n ) )
		endif
		var found = 0
		for i = 0 to count
			_ = text[i]
			found += 1
		next
		if found = count then
			done += 1
		endif
	next
	std.io.println( "stepped through {}", done )
endfunction
