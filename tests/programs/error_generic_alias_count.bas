' EXPECT: error alias X takes 2 types, not 1
' X reorders its types, so it is an ALIAS and not another name for the class
import std.hash_map
alias X( of K, V ) = std.HashMap( of V, K )

function Main( ) as Int32
	var value as X( of Int64 )
	_ = value
	return 0
endfunction
