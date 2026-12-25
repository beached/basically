' EXPECT: error does not support
function Main( ) as Int32
	var v = std.compile.read_file( Boolean[], "embed_data/hello.txt" )
	return v.size( ) as Int32
endfunction
