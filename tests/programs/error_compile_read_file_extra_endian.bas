' EXPECT: error no byte order
function Main( ) as Int32
	var v = std.compile.read_file( Byte[], "embed_data/hello.txt", std.Endian.little )
	return v.size( ) as Int32
endfunction
