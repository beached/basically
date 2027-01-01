' EXPECT: error declares a constructor
import std.process
import std.task

class Failure
	var code = 0

	function Failure( code as Int64 )
		self.code = code
	endfunction
endclass

function Fail( value as Int64 ) as Int64
	throw Failure( value )
endfunction

unsafe function Main( ) as Int32
	_ = std.process.isolate( Fail, 1 )
	return 0
endfunction
