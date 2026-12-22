' EXPECT: error DECLARE FUNCTION div: giving a DivResult by value is not supported yet.  Take it as a MUTABLE parameter, or as an array result
class DivResult layout c
	var quotient = 0 as Int32
	var remainder = 0 as Int32
endclass

declare function div lib "c" ( numerator as Int32, denominator as Int32 ) as DivResult

function Main( args as String[] ) as Int32
	return 0
endfunction
