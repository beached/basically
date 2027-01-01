' PROVIDES: std.json.Elements
' The elements of a JSON array, parsed one at a time as they are asked for
namespace std.json
	' foreach x in std.json.Elements( of T )( bytes ) gives each element as a T,
	' without making an array of them.  It holds a view of the bytes, and only
	' one pass can be made over it
	class Elements( of T )
		' At the next element, or past the end of the array
		private var reader = std.json.SimdReader( )
		' Whether the array is the whole text, so that nothing may follow it
		private var whole = true

		' Of the array that bytes hold
		function Elements( bytes as View( of Byte[] ) )
			reader.__set_input( bytes )
			__enter( )
		endfunction

		' Of the array at path, which is member names with . between them.  What
		' follows it is not checked
		function Elements( bytes as View( of Byte[] ), path as String )
			reader.__set_input( bytes )
			whole = false
			var name as Byte[]
			foreach byte in std.as_bytes( path )
				if ( byte as UInt8 ) = 46u8 then
					__find( String( name ) )
					name = Byte[0]
				else
					name.append( byte )
				endif
			next
			__find( String( name ) )
			__enter( )
		endfunction

		' Whether the end of the array has not been reached.  Nothing is read or
		' checked
		function has_more( ) as Boolean
			return reader.__has_next( )
		endfunction

		' The next element.  Throws std.json.ParseError when it, or what follows
		' it, is wrong, after which the range is not to be used
		function pull( ) as T
			pre( has_more( ), "no more elements" )
			var result = std.json.auto.parse( T, reader )
			__next( )
			return result
		endfunction

		' Goes into the object that reading is at, to the value of its member name
		private function __find( name as String )
			reader.begin_object( )
			while reader.has_member( )
				if reader.read_key( ) = name then
					return
				endif
				reader.skip( )
			wend
			throw reader.error( std.json.ParseReason.missing_member, "The member " + name + " is missing" )
		endfunction

		private function __enter( )
			reader.begin_array( )
			__next( )
		endfunction

		' Takes the , or ] after a value
		private function __next( )
			reader.__next_element( )
			if whole and not reader.__has_next( ) then
				reader.finish( )
			endif
		endfunction
	endclass
endnamespace
