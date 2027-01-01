' EXPECT: error not a multiple
function Main( ) as Int32
	var v = std.compile.read_file( Int32[], "embed_data/odd5.bin", std.Endian.little )
	return v.size( ) as Int32
endfunction
