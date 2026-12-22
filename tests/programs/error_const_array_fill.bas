' EXPECT: error Fill( ) changes the array, and a CONST cannot be changed
const primes = { 2, 3, 5 }
function Main( args as String[] ) as Int32
	primes.Fill( 1 )
	return 0
endfunction
