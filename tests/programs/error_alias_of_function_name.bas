' EXPECT: error ALIAS twice: twice is already a FUNCTION
function twice( x as Int64 ) as Int64
	return x * 2
endfunction
alias twice = Int64

function Main( ) as Int32
	return 0
endfunction
