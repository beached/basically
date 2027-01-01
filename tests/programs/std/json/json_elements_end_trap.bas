' EXPECT: trap
' pull past the end of the array
import std.json

function Main( )
	readonly var text = "[1]"
	var items = std.json.Elements( of Int64 )( std.as_bytes( text ) )
	std.io.println( "{}", items.pull( ) )
	std.io.println( "{}", items.pull( ) )
endfunction
