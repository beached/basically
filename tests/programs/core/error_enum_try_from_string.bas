' EXPECT: error Color.try_from() needs an integer
enum Color
	Red
	Green
endenum

function Main( ) as Int32
	var c = Color.try_from( "Red" )
	return 0
endfunction
