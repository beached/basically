' EXPECT: exit 0
' OUTPUT: green 5 TRUE
import hues

function Main( args as String[] ) as Int32
	var hue = hues.Mix( )
	std.io.println( "{} {} {}", hue, hue as Int32, hue = hues.Hue.green )
	return 0
endfunction
