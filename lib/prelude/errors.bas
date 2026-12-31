' ----------------------------------------------------------------------------
' Errors
' ----------------------------------------------------------------------------

' A simple error to throw, with a message, a code, or both.  It is not special
' to the language
namespace std
	' The way an error took, from its THROW through each call that it left, when it
	' is a member variable of the error.  Each place is a Handle to a constant: two
	' C strings, such as "a.bas:4" and " in Load".  They last as long as the
	' program, so any thread can have one.  most is how many it keeps, and only
	' std.refl.stack_trace makes one that keeps any
	class StackTrace unsafe sendable
		private var most = 0
		private var places as Handle[]

		function StackTrace( )
		endfunction

		' For the compiler, when an error is thrown or leaves a call
		cold unsafe function __Add( place as Handle )
			if places.size( ) < most then
				places.append( place )
			endif
		endfunction

		unsafe function __Keep( calls as Int64 )
			most = calls
		endfunction

		unsafe function is_empty( ) as Boolean
			return places.is_empty( )
		endfunction

		' How many calls it has
		unsafe function size( ) as Int64
			return places.size( )
		endfunction

		' A line for each call, the last one first, such as "  a.bas:4 in Load"
		unsafe operator as String
			var text = ""
			for n = 0 to places.size( )
				var parts = std.sys.view( Handle, places[n], 2 )
				if n > 0 then
					text.append( "\n" )
				endif
				text.append( "  " + __TextAt( parts[0] ) + __TextAt( parts[1] ) )
			next
			return text
		endoperator
	endclass
endnamespace

namespace std.refl
	' A trace that keeps up to the number of calls given, for a member variable of
	' an error.  It is empty until the error is thrown
	function stack_trace( calls as Int64 const = 128 ) as std.StackTrace
		var result as std.StackTrace
		result.__Keep( calls )
		return result
	endfunction
endnamespace

namespace std
	class ErrorType
		var code = -1 as Int32
		private var text = ""

		function ErrorType( )
		endfunction

		function ErrorType( readonly message as String, code as Int32 )
			self.code = code
			text = message
		endfunction

		function ErrorType( readonly message as String )
			text = message
		endfunction

		function ErrorType( code as Int32 )
			self.code = code
		endfunction

		function message( ) as String
			return text
		endfunction
	endclass
endnamespace

namespace std
	' An ErrorType that also has a stack trace, which is printed when nothing
	' catches it.  calls is the most of them to keep, and 0 is none
	class TracedError
		var code = -1 as Int32
		private var text = ""
		private var trace as std.StackTrace

		function TracedError( )
		endfunction

		function TracedError( readonly message as String, code as Int32 = -1, calls as Int64 const = 128 )
			self.code = code
			text = message
			trace = std.refl.stack_trace( calls )
		endfunction

		function message( ) as String
			return text
		endfunction

		function stack_trace( ) as String
			return trace as String
		endfunction
	endclass
endnamespace
