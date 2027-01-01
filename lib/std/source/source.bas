' PROVIDES: std.Source
' import std.source: std.Source, where bytes that are all in memory come from

namespace std
	' read( from, work ) calls work once with a View of the bytes, and gives what
	' work gives.  A type of your own needs only read( work ), and no block
	customizable class Source( of T )
		function read( of F )( readonly from as T, work as F ) where std.is_callable( F, View( of Byte[] ) )
			return from.read( work )
		endfunction
	endclass

	customize std.Source( of Byte[] )
		function read( of F )( readonly from as Byte[], work as F )
			return work( from.view( ) )
		endfunction
	endcustomize

	' A view is given to work as it is
	customize std.Source( of View( of Byte[] ) )
		function read( of F )( readonly from as View( of Byte[] ), work as F )
			return work( from )
		endfunction
	endcustomize

	customize std.Source( of MutableView( of Byte[] ) )
		function read( of F )( readonly from as MutableView( of Byte[] ), work as F )
			return work( from.view( ) )
		endfunction
	endcustomize

	' The units of text, which are not copied
	customize std.Source( of Char8[] )
		function read( of F )( readonly from as Char8[], work as F )
			return work( std.as_bytes( from ) )
		endfunction
	endcustomize

	' The UTF-8 of the text, which is not copied
	customize std.Source( of String )
		function read( of F )( readonly from as String, work as F )
			return from.__ReadView( work )
		endfunction
	endcustomize

	customize std.Source( of std.io.MappedFile )
		function read( of F )( readonly from as std.io.MappedFile, work as F )
			return from.__ReadView( work )
		endfunction
	endcustomize
endnamespace
