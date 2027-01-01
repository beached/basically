' EXPECT: exit 0
' OUTPUT: 0 differences
' std.json.Reader and its skip compared with a simple reader, over generated
' text: JSON, JSON that was damaged, and bytes at random.  They have to agree on
' whether it is JSON, on the reason and offset of an error, on where the value
' ends, and on what it holds.  The seed is fixed, so a run can be repeated
import std.json

' Lehmer's generator, which needs no arithmetic that overflows
class Random
	var state as Int64

	function Random( seed as Int64 )
		state = seed
	endfunction

	function below( n as Int64 ) as Int64
		state = state * 48271 % 2147483647
		return state % n
	endfunction
endclass

function code( readonly text as String ) as Int64
	return ( std.as_bytes( text )[0] as UInt8 ) as Int64
endfunction

function add( out as Byte[] mutable, unit as Int64 )
	out.append( ( unit as UInt8 ) as Byte )
endfunction

function add_text( out as Byte[] mutable, readonly text as String )
	foreach byte in std.as_bytes( text )
		out.append( byte )
	next
endfunction

function unit_at( readonly bytes as Byte[], n as Int64 ) as Int64
	return ( bytes[n] as UInt8 ) as Int64
endfunction

function same( readonly a as Byte[], readonly b as Byte[] ) as Boolean
	if a.size( ) <> b.size( ) then
		return false
	endif
	for n = 0 to a.size( )
		if unit_at( a, n ) <> unit_at( b, n ) then
			return false
		endif
	next
	return true
endfunction

' Text that shows every byte
function printable( readonly bytes as Byte[] ) as String
	var out = Byte[0]
	for n = 0 to bytes.size( )
		var unit = unit_at( bytes, n )
		if unit >= 32 and unit < 127 then
			add( out, unit )
		else
			add_text( out, $"<{unit}>" )
		endif
	next
	return String( out )
endfunction

' ---- The simple reader

class Bad
	var reason as std.json.ParseReason
	var offset as Int64
endclass

' Where the first code point is that is not UTF-8, from the table in RFC 3629,
' or -1
function first_bad( readonly bytes as Byte[] ) as Int64
	var n = 0
	while n < bytes.size( )
		var lead = unit_at( bytes, n )
		var more = 0
		var low = 128
		var high = 191
		if lead < 128 then
			more = 0
		elseif lead >= 194 and lead <= 223 then
			more = 1
		elseif lead >= 224 and lead <= 239 then
			more = 2
			if lead = 224 then
				low = 160
			elseif lead = 237 then
				high = 159
			endif
		elseif lead >= 240 and lead <= 244 then
			more = 3
			if lead = 240 then
				low = 144
			elseif lead = 244 then
				high = 143
			endif
		else
			return n
		endif
		if n + more >= bytes.size( ) then
			return n
		endif
		for m = 1 to more + 1
			var unit = unit_at( bytes, n + m )
			if unit < low or unit > high then
				return n
			endif
			low = 128
			high = 191
		next
		n = n + more + 1
	wend
	return -1
endfunction

function is_utf8( readonly bytes as Byte[] ) as Boolean
	return first_bad( bytes ) < 0
endfunction

' The reader checks the whole input before it reads any of it
function check_utf8( readonly input as Byte[] )
	var at = first_bad( input )
	if at >= 0 then
		throw Bad( std.json.ParseReason.invalid_string, at )
	endif
endfunction

' Reads a whole value, and writes what it holds to held.  With numbers, a
' number has to fit a Float64, and is held as one.  Without, as for skip, only
' its spelling counts
class Simple
	var input as Byte[]
	var numbers as Boolean
	var pos = 0
	var held as Byte[]

	function Simple( bytes as Byte[], fit_numbers as Boolean )
		input = bytes
		numbers = fit_numbers
	endfunction

	function fail( reason as std.json.ParseReason )
		throw Bad( reason, pos )
	endfunction

	function space( )
		while pos < input.size( )
			var unit = unit_at( input, pos )
			if unit <> 32 and unit <> 9 and unit <> 10 and unit <> 13 then
				return
			endif
			pos = pos + 1
		wend
	endfunction

	function need( ) as Int64
		if pos >= input.size( ) then
			fail( std.json.ParseReason.unexpected_end )
		endif
		return unit_at( input, pos )
	endfunction

	function peek( readonly text as String ) as Boolean
		return pos < input.size( ) and unit_at( input, pos ) = code( text )
	endfunction

	function is_digit( unit as Int64 ) as Boolean
		return unit >= code( "0" ) and unit <= code( "9" )
	endfunction

	function digits( )
		if not is_digit( need( ) ) then
			fail( std.json.ParseReason.invalid_number )
		endif
		while pos < input.size( ) and is_digit( unit_at( input, pos ) )
			pos = pos + 1
		wend
	endfunction

	function hex4( ) as Int64
		var result = 0
		for _ = 0 to 4
			var unit = need( )
			var digit = -1
			if is_digit( unit ) then
				digit = unit - code( "0" )
			elseif unit >= code( "a" ) and unit <= code( "f" ) then
				digit = unit - code( "a" ) + 10
			elseif unit >= code( "A" ) and unit <= code( "F" ) then
				digit = unit - code( "A" ) + 10
			endif
			if digit < 0 then
				fail( std.json.ParseReason.invalid_string )
			endif
			result = result * 16 + digit
			pos = pos + 1
		next
		return result
	endfunction

	function encode( text as Byte[] mutable, point as Int64 )
		if point < 128 then
			add( text, point )
		elseif point < 2048 then
			add( text, 192 + point / 64 )
			add( text, 128 + point % 64 )
		elseif point < 65536 then
			add( text, 224 + point / 4096 )
			add( text, 128 + point / 64 % 64 )
			add( text, 128 + point % 64 )
		else
			add( text, 240 + point / 262144 )
			add( text, 128 + point / 4096 % 64 )
			add( text, 128 + point / 64 % 64 )
			add( text, 128 + point % 64 )
		endif
	endfunction

	function escape( text as Byte[] mutable )
		pos = pos + 1
		var unit = need( )
		pos = pos + 1
		if unit = code( "\"" ) or unit = code( "\\" ) or unit = code( "/" ) then
			add( text, unit )
		elseif unit = code( "b" ) then
			add( text, 8 )
		elseif unit = code( "f" ) then
			add( text, 12 )
		elseif unit = code( "n" ) then
			add( text, 10 )
		elseif unit = code( "r" ) then
			add( text, 13 )
		elseif unit = code( "t" ) then
			add( text, 9 )
		elseif unit = code( "u" ) then
			var point = hex4( )
			if point >= 55296 and point < 56320 then
				var low = 0
				if need( ) = code( "\\" ) then
					pos = pos + 1
					if need( ) = code( "u" ) then
						pos = pos + 1
						low = hex4( )
					endif
				endif
				if low < 56320 or low >= 57344 then
					fail( std.json.ParseReason.invalid_string )
				endif
				point = 65536 + ( point - 55296 ) * 1024 + ( low - 56320 )
			elseif point >= 56320 and point < 57344 then
				fail( std.json.ParseReason.invalid_string )
			endif
			encode( text, point )
		else
			fail( std.json.ParseReason.invalid_string )
		endif
	endfunction

	function text_value( )
		var quote = pos
		pos = pos + 1
		var text = Byte[0]
		while need( ) <> code( "\"" )
			var unit = need( )
			if unit < 32 then
				fail( std.json.ParseReason.invalid_string )
			elseif unit = code( "\\" ) then
				escape( text )
			else
				add( text, unit )
				pos = pos + 1
			endif
		wend
		pos = pos + 1
		if not is_utf8( text ) then
			throw Bad( std.json.ParseReason.invalid_string, quote )
		endif
		add_text( held, $"s{text.size( )}:" )
		foreach byte in text
			held.append( byte )
		next
	endfunction

	function literal( readonly word as String )
		foreach byte in std.as_bytes( word )
			if need( ) <> ( ( byte as UInt8 ) as Int64 ) then
				fail( std.json.ParseReason.unexpected_token )
			endif
			pos = pos + 1
		next
		add_text( held, word )
	endfunction

	function number_value( )
		var start = pos
		if peek( "-" ) then
			pos = pos + 1
		endif
		if need( ) = code( "0" ) then
			pos = pos + 1
		else
			digits( )
		endif
		if peek( "." ) then
			pos = pos + 1
			digits( )
		endif
		if peek( "e" ) or peek( "E" ) then
			pos = pos + 1
			if peek( "+" ) or peek( "-" ) then
				pos = pos + 1
			endif
			digits( )
		endif
		add_text( held, "#" )
		if numbers then
			var spelled = Byte[0]
			for n = start to pos
				spelled.append( input[n] )
			next
			var result = 0.0
			var parsed = std.numeric.from_chars( spelled, result )
			if not parsed.ok( ) then
				throw Bad( std.json.ParseReason.number_out_of_range, start )
			endif
			add_text( held, $"{result}" )
		endif
	endfunction

	function value( depth as Int64 )
		space( )
		var unit = need( )
		if unit = code( "[" ) or unit = code( "{" ) then
			if depth = 512 then
				fail( std.json.ParseReason.too_deep )
			endif
			var object = unit = code( "{" )
			var close = code( "]" )
			if object then
				close = code( "}" )
			endif
			pos = pos + 1
			add( held, unit )
			space( )
			if need( ) = close then
				pos = pos + 1
				add( held, close )
				return
			endif
			while true
				if object then
					space( )
					if need( ) <> code( "\"" ) then
						fail( std.json.ParseReason.unexpected_token )
					endif
					text_value( )
					space( )
					if need( ) <> code( ":" ) then
						fail( std.json.ParseReason.unexpected_token )
					endif
					pos = pos + 1
				endif
				value( depth + 1 )
				add_text( held, ";" )
				space( )
				var next_unit = need( )
				if next_unit = close then
					pos = pos + 1
					add( held, close )
					return
				endif
				if next_unit <> code( "," ) then
					fail( std.json.ParseReason.unexpected_token )
				endif
				pos = pos + 1
			wend
		elseif unit = code( "\"" ) then
			text_value( )
		elseif unit = code( "t" ) then
			literal( "true" )
		elseif unit = code( "f" ) then
			literal( "false" )
		elseif unit = code( "n" ) then
			literal( "null" )
		elseif unit = code( "-" ) or is_digit( unit ) then
			number_value( )
		else
			fail( std.json.ParseReason.unexpected_token )
		endif
	endfunction
endclass

' ---- The two readers on one input

class Outcome
	var ok = false
	var reason as std.json.ParseReason
	var offset = 0
	var held as Byte[]

	operator as String
		if ok then
			return $"a value that ends at {offset}: {printable( held )}"
		endif
		return $"{reason} at {offset}"
	endoperator
endclass

' The whole input, as one value and nothing else
function simple_read( readonly input as Byte[], numbers as Boolean ) as Outcome
	var simple = Simple( input, numbers )
	var result as Outcome
	try
		check_utf8( input )
		simple.value( 0 )
		simple.space( )
		result.offset = simple.pos
		if simple.pos < input.size( ) then
			simple.fail( std.json.ParseReason.unexpected_token )
		endif
		result.ok = true
		result.held = simple.held
	catch( bad as Bad )
		result.reason = bad.reason
		result.offset = bad.offset
	endtry
	return result
endfunction

function skip_read( readonly input as Byte[] ) as Outcome
	var result as Outcome
	try
		var reader = std.json.Reader( input.view( ) )
		reader.skip( )
		result.offset = reader.position( )
		reader.finish( )
		result.ok = true
	catch( e as std.json.ParseError )
		result.reason = e.reason
		result.offset = e.offset
	endtry
	return result
endfunction

' Reads a value with the function for its kind.  Keys are sometimes asked for
' by name first, as reading a class does.  Some of the names cannot be in a key
' without escapes
function walk( reader as std.json.Reader mutable, held as Byte[] mutable, random as Random mutable )
	var kind = reader.kind( )
	switch kind
		case std.json.Kind.null
			reader.read_null( )
			add_text( held, "null" )
		case std.json.Kind.boolean
			if reader.read_boolean( ) then
				add_text( held, "true" )
			else
				add_text( held, "false" )
			endif
		case std.json.Kind.number
			var number = reader.read_number( Float64 )
			add_text( held, $"#{number}" )
		case std.json.Kind.string
			walk_string( held, reader.read_string( ) )
		case std.json.Kind.array
			reader.begin_array( )
			add_text( held, "[" )
			while reader.has_element( )
				walk( reader, held, random )
				add_text( held, ";" )
			wend
			add_text( held, "]" )
		case std.json.Kind.object
			reader.begin_object( )
			add_text( held, "{" )
			while reader.has_member( )
				var names = { "", "a", "ab", "é", "\\n", "\\\\", "\\\"", "a\"", "\n" }
				var name = names[random.below( names.size( ) )]
				if reader.match_key( name ) then
					walk_string( held, name )
				else
					walk_string( held, reader.read_key( ) )
				endif
				walk( reader, held, random )
				add_text( held, ";" )
			wend
			add_text( held, "}" )
	endswitch
endfunction

function walk_string( held as Byte[] mutable, readonly text as String )
	var bytes = text as Byte[]
	add_text( held, $"s{bytes.size( )}:" )
	foreach byte in bytes
		held.append( byte )
	next
endfunction

function walk_read( readonly input as Byte[], random as Random mutable ) as Outcome
	var result as Outcome
	var held = Byte[0]
	try
		var reader = std.json.Reader( input.view( ) )
		walk( reader, held, random )
		result.offset = reader.position( )
		reader.finish( )
		result.ok = true
		result.held = held
	catch( e as std.json.ParseError )
		result.reason = e.reason
		result.offset = e.offset
	endtry
	return result
endfunction

' ---- Integers, which have their own rules

' Whether the digits are a bigger number than limit
function is_over( readonly digits as Byte[], readonly limit as String ) as Boolean
	var most = std.as_bytes( limit )
	if digits.size( ) <> most.size( ) then
		return digits.size( ) > most.size( )
	endif
	for n = 0 to digits.size( )
		var a = unit_at( digits, n )
		var b = ( most[n] as UInt8 ) as Int64
		if a <> b then
			return a > b
		endif
	next
	return false
endfunction

' most and least are the digits of the biggest number of a type, and of the
' smallest without its -, which is empty for an unsigned type
function simple_integer( readonly input as Byte[], readonly most as String, readonly least as String ) as Outcome
	var simple = Simple( input, false )
	var result as Outcome
	try
		check_utf8( input )
		simple.space( )
		var start = simple.pos
		var unit = simple.need( )
		if unit <> code( "-" ) and not simple.is_digit( unit ) then
			simple.fail( std.json.ParseReason.unexpected_token )
		endif
		var negative = unit = code( "-" )
		if negative and least = "" then
			' The spelling is checked first, then the - is refused
			simple.pos = simple.pos + 1
			simple.digits( )
			if simple.peek( "." ) then
				simple.pos = simple.pos + 1
				simple.digits( )
			endif
			if simple.peek( "e" ) or simple.peek( "E" ) then
				simple.pos = simple.pos + 1
				if simple.peek( "+" ) or simple.peek( "-" ) then
					simple.pos = simple.pos + 1
				endif
				simple.digits( )
			endif
			throw Bad( std.json.ParseReason.number_out_of_range, start )
		endif
		if negative then
			simple.pos = simple.pos + 1
		endif
		var first = simple.pos
		if simple.need( ) = code( "0" ) then
			simple.pos = simple.pos + 1
		else
			simple.digits( )
		endif
		if simple.peek( "." ) or simple.peek( "e" ) or simple.peek( "E" ) then
			throw Bad( std.json.ParseReason.invalid_number, start )
		endif
		var digits = Byte[0]
		for n = first to simple.pos
			digits.append( input[n] )
		next
		var over = false
		if negative then
			over = is_over( digits, least )
		else
			over = is_over( digits, most )
		endif
		if over then
			throw Bad( std.json.ParseReason.number_out_of_range, start )
		endif
		simple.space( )
		result.offset = simple.pos
		if simple.pos < input.size( ) then
			simple.fail( std.json.ParseReason.unexpected_token )
		endif
		result.ok = true
		if negative and ( digits.size( ) > 1 or unit_at( digits, 0 ) <> code( "0" ) ) then
			add_text( result.held, "-" )
		endif
		foreach byte in digits
			result.held.append( byte )
		next
	catch( bad as Bad )
		result.reason = bad.reason
		result.offset = bad.offset
	endtry
	return result
endfunction

function integer_read( T as Type const, readonly input as Byte[] ) as Outcome
	var result as Outcome
	try
		var reader = std.json.Reader( input.view( ) )
		var number = reader.read_number( T )
		result.offset = reader.position( )
		reader.finish( )
		result.ok = true
		add_text( result.held, $"{number}" )
	catch( e as std.json.ParseError )
		result.reason = e.reason
		result.offset = e.offset
	endtry
	return result
endfunction

function compare_integer( T as Type const, readonly input as Byte[], readonly most as String, readonly least as String ) as Int64
	var expected = simple_integer( input, most, least )
	var got = integer_read( T, input )
	if agree( expected, got ) and same( expected.held, got.held ) then
		return 0
	endif
	std.io.println( "{} from {}: expected {}, got {}", std.refl.typename( T ), printable( input ), expected as String, got as String )
	return 1
endfunction

function compare_integers( readonly input as Byte[] ) as Int64
	var found = compare_integer( Int8, input, "127", "128" )
	found = found + compare_integer( UInt8, input, "255", "" )
	found = found + compare_integer( Int64, input, "9223372036854775807", "9223372036854775808" )
	found = found + compare_integer( UInt64, input, "18446744073709551615", "" )
	found = found + compare_integer( Int128, input, "170141183460469231731687303715884105727", "170141183460469231731687303715884105728" )
	return found
endfunction

function agree( readonly a as Outcome, readonly b as Outcome ) as Boolean
	if a.ok <> b.ok or a.offset <> b.offset then
		return false
	endif
	if a.ok then
		return true
	endif
	return a.reason = b.reason
endfunction

' Gives the number of differences, and shows them
function compare( readonly input as Byte[], random as Random mutable ) as Int64
	var found = 0
	var expected = simple_read( input, false )
	var skipped = skip_read( input )
	' skip gives nothing of what it passes over
	expected.held = Byte[0]
	if not agree( expected, skipped ) then
		std.io.println( "skip of {}: expected {}, got {}", printable( input ), expected as String, skipped as String )
		found = found + 1
	endif
	var full = simple_read( input, true )
	var walked = walk_read( input, random )
	if not agree( full, walked ) or not same( full.held, walked.held ) then
		std.io.println( "read of {}: expected {}, got {}", printable( input ), full as String, walked as String )
		found = found + 1
	endif
	return found
endfunction

' ---- The inputs

function pick( out as Byte[] mutable, random as Random mutable, readonly choices as String[] )
	add_text( out, choices[random.below( choices.size( ) )] )
endfunction

function make_space( out as Byte[] mutable, random as Random mutable )
	while random.below( 6 ) = 0
		pick( out, random, { " ", "\t", "\n", "\r" } )
	wend
endfunction

function make_string( out as Byte[] mutable, random as Random mutable )
	add_text( out, "\"" )
	var count = random.below( 5 )
	for _ = 0 to count
		pick( out, random, { "a", "b", " ", "0", "{", "]", ",", ":", "é", "€", "😀", "\\\"", "\\\\", "\\/", "\\n", "\\b", "\\f", "\\r", "\\t", "\\u0041", "\\u00e9", "\\u20AC", "\\u0000", "\\ud83d\\ude00", "\\ud800", "\\udbff", "\\udc00", "\\udfff", "\\ud7ff", "\\ue000", "\\uFFFF", "\\ud800\\ue000", "\\udbff\\udfff", "\\ud800\\udbff" } )
	next
	add_text( out, "\"" )
endfunction

function make_digits( out as Byte[] mutable, random as Random mutable )
	var count = 1 + random.below( 4 )
	if random.below( 20 ) = 0 then
		count = 15 + random.below( 30 )
	endif
	for _ = 0 to count
		add( out, code( "0" ) + random.below( 10 ) )
	next
endfunction

function make_number( out as Byte[] mutable, random as Random mutable )
	if random.below( 3 ) = 0 then
		add_text( out, "-" )
	endif
	if random.below( 4 ) = 0 then
		add_text( out, "0" )
	else
		add( out, code( "1" ) + random.below( 9 ) )
		if random.below( 2 ) = 0 then
			make_digits( out, random )
		endif
	endif
	if random.below( 3 ) = 0 then
		add_text( out, "." )
		make_digits( out, random )
	endif
	if random.below( 4 ) = 0 then
		pick( out, random, { "e", "E", "e+", "e-", "E+", "E-" } )
		if random.below( 4 ) = 0 then
			pick( out, random, { "300", "308", "309", "324", "400", "99999999999999999999" } )
		else
			make_digits( out, random )
		endif
	endif
endfunction

' A number at the edge of an integer type, spelled right or not
function make_integer( random as Random mutable ) as Byte[]
	var result = Byte[0]
	make_space( result, random )
	if random.below( 3 ) = 0 then
		add_text( result, "-" )
	endif
	if random.below( 5 ) = 0 then
		add_text( result, "0" )
	endif
	pick( result, random, { "", "0", "1", "7", "126", "127", "128", "129", "255", "256", "300", "9223372036854775807", "9223372036854775808", "9223372036854775809", "18446744073709551615", "18446744073709551616", "170141183460469231731687303715884105727", "170141183460469231731687303715884105728", "170141183460469231731687303715884105729", "99999999999999999999999999999999999999999" } )
	if random.below( 3 ) = 0 then
		pick( result, random, { ".", ".5", "e", "e2", "E+2", "x", "-", ",1", "0" } )
	endif
	make_space( result, random )
	return result
endfunction

function make_value( out as Byte[] mutable, random as Random mutable, depth as Int64 )
	make_space( out, random )
	var choice = random.below( 10 )
	if depth > 3 and choice >= 6 then
		choice = random.below( 6 )
	endif
	if choice = 0 then
		pick( out, random, { "true", "false", "null" } )
	elseif choice <= 2 then
		make_number( out, random )
	elseif choice <= 5 then
		make_string( out, random )
	elseif choice <= 7 then
		add_text( out, "[" )
		make_space( out, random )
		var count = random.below( 4 )
		for n = 0 to count
			if n > 0 then
				add_text( out, "," )
			endif
			make_value( out, random, depth + 1 )
		next
		add_text( out, "]" )
	else
		add_text( out, "{" )
		make_space( out, random )
		var count = random.below( 4 )
		for n = 0 to count
			if n > 0 then
				add_text( out, "," )
			endif
			make_space( out, random )
			if random.below( 4 ) = 0 then
				add_text( out, "\"a\"" )
			else
				make_string( out, random )
			endif
			make_space( out, random )
			add_text( out, ":" )
			make_value( out, random, depth + 1 )
		next
		add_text( out, "}" )
	endif
	make_space( out, random )
endfunction

' A byte that means something to a reader, or any byte at all
function some_unit( random as Random mutable ) as Int64
	if random.below( 4 ) = 0 then
		return random.below( 256 )
	endif
	var text = "[]{}:,\"\\/-+.eE0123456789truefalsnu \t\n\rdDabcxfF"
	var meaningful = std.as_bytes( text )
	return ( meaningful[random.below( meaningful.size( ) )] as UInt8 ) as Int64
endfunction

' Bytes near the edges of what is UTF-8
function utf8_unit( random as Random mutable ) as Int64
	var edges = { 0, 31, 32, 127, 128, 143, 144, 159, 160, 191, 192, 193, 194, 223, 224, 237, 238, 239, 240, 244, 245, 255 }
	return edges[random.below( edges.size( ) )]
endfunction

' Changes, adds, removes and copies bytes, and cuts the end off
function damage( readonly input as Byte[], random as Random mutable ) as Byte[]
	var result = input
	var times = 1 + random.below( 3 )
	for _ = 0 to times
		if result.is_empty( ) then
			add( result, some_unit( random ) )
			continue
		endif
		var at = random.below( result.size( ) )
		var choice = random.below( 6 )
		var changed = Byte[0]
		for n = 0 to result.size( )
			if n <> at then
				changed.append( result[n] )
			elseif choice = 0 then
				add( changed, some_unit( random ) )
			elseif choice = 1 then
				add( changed, utf8_unit( random ) )
			elseif choice = 2 then
				add( changed, some_unit( random ) )
				changed.append( result[n] )
			elseif choice = 3 then
				continue
			elseif choice = 4 then
				changed.append( result[n] )
				changed.append( result[n] )
			else
				break
			endif
		next
		result = changed
	next
	return result
endfunction

' A string of bytes from around the edges of UTF-8
function make_utf8_string( random as Random mutable ) as Byte[]
	var result = Byte[0]
	add_text( result, "\"" )
	var count = 1 + random.below( 5 )
	for _ = 0 to count
		add( result, utf8_unit( random ) )
	next
	add_text( result, "\"" )
	return result
endfunction

' Arrays and objects about as deep as Reader allows
function make_deep( random as Random mutable ) as Byte[]
	var result = Byte[0]
	var depth = 510 + random.below( 6 )
	var closes = Byte[0]
	for _ = 0 to depth
		if random.below( 2 ) = 0 then
			add_text( result, "[" )
			add_text( closes, "]" )
		else
			add_text( result, "{\"a\":" )
			add_text( closes, "}" )
		endif
	next
	add_text( result, "1" )
	while not closes.is_empty( )
		result.append( closes.pop( ) )
	wend
	return result
endfunction

function Main( ) as Int32
	var random = Random( 20261231 )
	var found = 0
	var round = 0
	while round < 4000 and found < 10
		var valid = Byte[0]
		make_value( valid, random, 0 )
		found = found + compare( valid, random )
		found = found + compare( damage( valid, random ), random )
		found = found + compare( damage( valid, random ), random )

		var noise = Byte[0]
		var count = random.below( 12 )
		for _ = 0 to count
			add( noise, some_unit( random ) )
		next
		found = found + compare( noise, random )
		found = found + compare( make_utf8_string( random ), random )
		var integer = make_integer( random )
		found = found + compare_integers( integer )
		found = found + compare_integers( damage( integer, random ) )
		found = found + compare_integers( noise )
		round = round + 1
	wend
	for _ = 0 to 20
		var deep = make_deep( random )
		found = found + compare( deep, random )
		found = found + compare( damage( deep, random ), random )
	next
	std.io.println( "{} differences", found )
	return 0
endfunction
