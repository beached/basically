' EXPECT: error needs Narrow.to_chars to work as to_chars( units ) and as to_chars( units, start )
class Narrow
	function to_chars( units mutable ) as std.numeric.FormatResult
		return std.numeric.FormatResult( units.size( ), 0 )
	endfunction
endclass

function Main( )
	var out = Char8[4]
	_ = std.numeric.to_chars( out, Narrow( ) )
endfunction
