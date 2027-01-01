' EXPECT: error A statement that changes an element of a variable cannot also pass that variable as mutable
function Grow( values mutable ) as Int64
	values.resize( 100 )
	return 5
endfunction

class Box
	var last as Int64

	operator []( _ as Int64 ) as Int64
		return last
	endoperator

	operator []=( _ as Int64, value as Int64 )
		last = value
	endoperator
endclass

function Main( ) as Int32
	var boxes = Box[1]
	boxes[0][0] = Grow( boxes )
	return 0
endfunction
