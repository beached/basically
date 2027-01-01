' EXPECT: error declare function calloc: free Release must name a lib function that takes one Handle
declare function calloc lib "c" ( count as UInt64, size as UInt64 ) as Int32[] length count free Release

function Release( n as Int64 )
endfunction

function Main( args as String[] ) as Int32
	return 0
endfunction
