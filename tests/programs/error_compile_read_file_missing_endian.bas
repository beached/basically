' EXPECT: error std.Endian
function Main( ) as Int32
	var v = std.compile.read_file( Int64[], "embed_data/i64_le.bin" )
	return v.size( ) as Int32
endfunction
