' EXPECT: error same needs is_whole( std.String ), which is false
function is_whole( T as Type const ) as Boolean
	return T is Int32 or T is Int64
endfunction

customizable class H( of T )
	function twice( of U )( v as U ) as U where is_whole( U )
	function same( v as T ) as T
endclass

customize H( of String )
	function twice( of U )( v as U ) as U
		return v
	endfunction

	function same( v as String ) as String where is_whole( String )
		return v
	endfunction
endcustomize

function Main( ) as Int32
	return 0
endfunction
