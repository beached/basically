' EXPECT: error not valid UTF-8
function Main( ) as Int32
	var s = std.compile.read_file( String, "embed_data/bad_utf8.bin" )
	return s.size( ) as Int32
endfunction
