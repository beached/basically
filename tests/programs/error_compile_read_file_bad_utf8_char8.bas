' EXPECT: error not valid UTF-8
function Main( ) as Int32
	var u = std.compile.read_file( Char8[], "embed_data/bad_utf8.bin" )
	return u.size( ) as Int32
endfunction
