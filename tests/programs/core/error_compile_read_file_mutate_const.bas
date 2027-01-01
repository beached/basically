' EXPECT: error const
const data = std.compile.read_file( Byte[], "embed_data/hello.txt" )

function Main( ) as Int32
	data[0] = 0 as UInt8 as Byte
	return 0
endfunction
