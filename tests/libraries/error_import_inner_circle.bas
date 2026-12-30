' EXPECT: error Libraries cannot import each other in a circle: ring_c imports ring_c.inner imports ring_c
import ring_c

function Main( _ as String[] ) as Int32
	return 0
endfunction
