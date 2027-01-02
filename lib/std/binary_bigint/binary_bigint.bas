' PROVIDES: std.binary.bigint
' std.BigInt in std.binary.  It is beside std.binary so that only the programs
' that want it compile std.bigint
import std.bigint
import std.binary

customize std.Binary( of std.BigInt )
	unsafe function write( out as std.binary.Writer mutable, readonly value as std.BigInt )
		var bytes = value.to_bytes_le( )
		out.write( bytes )
	endfunction

	unsafe function read( from as std.binary.Reader mutable ) as std.BigInt
		var result = std.BigInt( )
		result.from_bytes_le( from.read( Byte[] ) )
		return result
	endfunction
endcustomize
