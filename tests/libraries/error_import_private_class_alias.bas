' EXPECT: error alias Secret is private to class shapes.Tile
import shapes

function Main( args as String[] ) as Int32
	var x as shapes.Tile.Secret
	return 0
endfunction
