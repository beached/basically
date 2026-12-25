' EXPECT: exit 0
' OUTPUT: Hello, embedded world!
' OUTPUT: Hello, embedded world!!
' OUTPUT: 63
' OUTPUT: 4 255 254 0 1
' OUTPUT: 0
' OUTPUT: 1 -2 305419896
' OUTPUT: 1 -2 305419896
' OUTPUT: 42 -1000000000000
' OUTPUT: 123456789012345678901234567890
' OUTPUT: 1.5 -2.25
' OUTPUT: 305419895

const data_dir = "embed_data/"
const hello_const = std.compile.read_file( String, data_dir + "hello.txt" )
const hello_bang = hello_const + "!"
const raw_bytes = std.compile.read_file( Byte[], "embed_data/bad_utf8.bin" )
const empty_bytes = std.compile.read_file( Byte[], "embed_data/empty.bin" )
const ints_le = std.compile.read_file( Int32[], "embed_data/ints_le.bin", std.Endian.little )
const ints_be = std.compile.read_file( Int32[], "embed_data/ints_be.bin", std.Endian.big )
const i64s = std.compile.read_file( Int64[], "embed_data/i64_le.bin", std.Endian.little )
const i128s = std.compile.read_file( Int128[], "embed_data/i128_le.bin", std.Endian.little )
const f64s = std.compile.read_file( Float64[], "embed_data/f64_le.bin", std.Endian.little )

function Sum32( values as Int32[] ) as Int64
	var total = 0
	foreach v in values
		total = total + v as Int64
	next
	return total
endfunction

const ctfe_sum = Sum32( ints_le )

function Main( ) as Int32
	' var String works just like a string literal (SSO and long UTF-8)
	var s = std.compile.read_file( String, "embed_data/hello.txt" )
	std.io.println( s )
	std.io.println( hello_bang )

	var long_s = std.compile.read_file( String, "embed_data/long_utf8.txt" )
	std.io.println( "{}", long_s.size( ) )

	' Char8[] embeds valid UTF-8 and can be mutated (copy-on-write)
	var units = std.compile.read_file( Char8[], "embed_data/hello.txt" )
	if units.size( ) <> 22 then
		return 1
	endif
	units[0] = "h".code_units( )[0]
	if String( units ) <> "hello, embedded world!" then
		return 2
	endif
	' Original constant is unaffected
	if hello_const <> "Hello, embedded world!" then
		return 3
	endif

	' Arbitrary binary Byte[] (non-UTF-8) and empty file
	std.io.println( "{} {} {} {} {}", raw_bytes.size( ), raw_bytes[0] as UInt8,
	                raw_bytes[1] as UInt8, raw_bytes[2] as UInt8, raw_bytes[3] as UInt8 )
	std.io.println( "{}", empty_bytes.size( ) )

	' Copy-on-write on var Byte[]
	var mutable_bytes = raw_bytes
	mutable_bytes[0] = 0 as UInt8 as Byte
	if raw_bytes[0] as UInt8 <> 255 or mutable_bytes[0] as UInt8 <> 0 then
		return 4
	endif

	' Little-endian and big-endian Int32[]
	std.io.println( "{} {} {}", ints_le[0], ints_le[1], ints_le[2] )
	std.io.println( "{} {} {}", ints_be[0], ints_be[1], ints_be[2] )

	' Int64[], Int128[], Float64[]
	std.io.println( "{} {}", i64s[0], i64s[1] )
	std.io.println( "{}", i128s[0] )
	std.io.println( "{} {}", f64s[0], f64s[1] )

	' CTFE over embedded data
	std.io.println( "{}", ctfe_sum )
	return 0
endfunction
