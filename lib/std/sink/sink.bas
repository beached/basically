' PROVIDES: std.Sink
' import std.sink: std.Sink, where bytes go

namespace std
	' Say what writes bytes to a type you do not own with
	'   customize std.Sink( of TheType )
	' A type of your own needs only write( bytes as View( of Byte[] ) ), and no
	' block
	customizable class Sink( of T )
		' Writes all of the bytes.  A sink that fails or is full throws
		function write( out as T mutable, readonly bytes as View( of Byte[] ) )
			out.write( bytes )
		endfunction

		' The same, of bytes that the caller knows are UTF-8, such as those of a
		' String.  A sink for text can take them without checking them
		unsafe function write_utf8( out as T mutable, readonly bytes as View( of Byte[] ), _ as std.optimization.PromiseValidData )
			write( out, bytes )
		endfunction

		' A hint that about count more bytes are coming
		function reserve( _ as T mutable, _ as Int64 )
		endfunction
	endclass

	' The bytes are added to the end
	customize std.Sink( of Byte[] )
		function write( out as Byte[] mutable, readonly bytes as View( of Byte[] ) )
			__AppendBytes( out, bytes )
		endfunction

		function reserve( out as Byte[] mutable, count as Int64 )
			out.reserve( out.size( ) + count )
		endfunction
	endcustomize

	' The bytes are added to the end of the text.  Each write is UTF-8 by
	' itself, so a character is not split between two; bytes that are not valid
	' UTF-8 throw
	customize std.Sink( of String )
		function write( out as String mutable, readonly bytes as View( of Byte[] ) )
			var copy = Byte[0]
			__AppendBytes( copy, bytes )
			out.append( std.try_decode_utf8( copy ).value_or_throw( std.Utf8Error( ) ) )
		endfunction

		unsafe function write_utf8( out as String mutable, readonly bytes as View( of Byte[] ), _ as std.optimization.PromiseValidData )
			out.__AppendUtf8( bytes )
		endfunction
	endcustomize

	' What a sink for text throws for bytes that are not UTF-8
	class Utf8Error
		operator as String
			return "Not valid UTF-8"
		endoperator
	endclass
endnamespace
