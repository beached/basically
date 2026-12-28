' EXPECT: exit 0
' OUTPUT: constant shared
' OUTPUT: one other
' OUTPUT: constant shared
' when in a function with a const parameter is decided again in the version
' made for each constant

function Which( n as Int64 const ) as String
	when std.refl.can_evaluate( n ) then
		return "constant"
	else
		return "shared"
	endwhen
endfunction

function Value( n as Int64 const ) as String
	when std.refl.can_evaluate( n ) then
		when n = 1 then
			return "one"
		else
			return "other"
		endwhen
	endwhen
	return "shared"
endfunction

class Box
	function which( n as Int64 const ) as String
		when std.refl.can_evaluate( n ) then
			return "constant"
		else
			return "shared"
		endwhen
	endfunction
endclass

function Main( args as String[] ) as Int32
	var count = args.size( )
	std.io.dumpln( " ", Which( 2 ), Which( count ) )
	std.io.dumpln( " ", Value( 1 ), Value( 2 ) )
	var box = Box( )
	std.io.dumpln( " ", box.which( 2 ), box.which( count ) )
	return 0
endfunction
