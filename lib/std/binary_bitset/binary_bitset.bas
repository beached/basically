' PROVIDES: std.binary.bitset
' std.Bitset and std.DynamicBitset in std.binary
import std.binary
import std.bitset

customize( of T ) std.Binary( of std.Bitset( of T ) )
	member word
endcustomize

customize std.Binary( of std.DynamicBitset )
	function write( out as std.binary.Writer mutable, readonly bits as std.DynamicBitset )
		var length = bits.size( )
		out.write( length )
		var i = 0
		while i < length
			var bit = bits[i]
			out.write( bit )
			i += 1
		wend
	endfunction

	function read( from as std.binary.Reader mutable ) as std.DynamicBitset
		var length = from.__length( )
		var bits = std.DynamicBitset( length )
		var i = 0
		while i < length
			bits[i] = from.read( Boolean )
			i += 1
		wend
		return bits
	endfunction
endcustomize
