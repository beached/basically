' EXPECT: error cannot find
function Main( ) as Int32
	var b = std.compile.read_file( Byte[], "embed_data/does_not_exist.bin" )
	return b.size( ) as Int32
endfunction
