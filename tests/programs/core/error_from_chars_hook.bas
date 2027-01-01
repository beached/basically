' EXPECT: error needs Narrow.from_chars to work as from_chars( units ) and as from_chars( units, start )
class Narrow
	function from_chars( units ) as std.numeric.ParseResult
		return std.numeric.ParseResult( units.size( ), 0 )
	endfunction
endclass

function Main( )
	var n = Narrow( )
	_ = std.numeric.from_chars( "1", n )
endfunction
