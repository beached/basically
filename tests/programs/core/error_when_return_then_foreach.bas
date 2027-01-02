' EXPECT: error comes after a return and can never run
' A foreach over members is replaced by copies of its body, which are still
' of the when that it was in
class Point
	var x = 1
endclass

function Count( T as Type const ) as Int64
	when true then
		return 0
		foreach m in std.refl.all_members( T )
			std.io.println( m.name )
		next
	endwhen
endfunction

function Main( ) as Int32
	std.io.println( "{}", Count( Point ) )
	return 0
endfunction
