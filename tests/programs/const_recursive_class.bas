' EXPECT: exit 0
' OUTPUT: 0 0
class Tree
	var n as Int64
	var kids as Tree[]
endclass

const leaf = Tree( )

function Main( ) as Int32
	std.io.println( "{} {}", leaf.n, leaf.kids.size( ) )
	return 0
endfunction
