' EXPECT: exit 0
' OUTPUT: ctor Shape(0)
' OUTPUT: ctor Shape(2) name:std.String=false,false size:Int64=false,true
' OUTPUT: all 3
' OUTPUT: Scale(2) values:Int64[] mutable=true by:Int64 readonly=true -> none
' OUTPUT: Scale(1) by:Int64 -> Int64
' OUTPUT: Grow private=false factor:Int64 -> Int64
' OUTPUT: Grow private=false factor:Int64 by:Int64 -> Int64
' OUTPUT: generic value:? count:Int64
' OUTPUT: inferred Float64 42
' OUTPUT: tagged: parse

class Tag
	var text = ""
endclass

class Shape
	var name = ""
	var size = 0

	function Shape( )
	endfunction

	@Tag( "parse" )
	function Shape( name as String, size as Int64 = 1 )
		self.name = name
		self.size = size
	endfunction

	private function Shape( other as Int32 )
		size = other as Int64
	endfunction

	function Grow( factor as Int64 ) as Int64
		return size * factor
	endfunction

	function Grow( factor as Int64, by as Int64 ) as Int64
		return size * factor + by
	endfunction
endclass

function Scale( values as Int64[] mutable, readonly by as Int64 )
	foreach value in values
		value = value * by
	next
endfunction

function Scale( by as Int64 ) as Int64
	return by
endfunction

function Keep( value, count as Int64 )
	_ = value
	_ = count
endfunction

function Half( )
	return 0.5
endfunction

function Main( ) as Int32
	foreach c in std.refl.constructors( Shape )
		std.io.print( "ctor {}({})", c.name, std.refl.parameter_count( c ) )
		foreach p in std.refl.parameters( c )
			std.io.print( " {}:{}={},{}", p.name, std.refl.typename( p ), std.refl.is_mutable( p ),
			            std.refl.has_default( p ) )
		next
		std.io.println( )
	next

	var count = 0
	foreach c in std.refl.all_constructors( Shape )
		count = c.index + 1
	next
	std.io.dumpln( " ", "all", count )

	foreach f in std.refl.overloads( Scale )
		std.io.print( "{}({})", f.name, std.refl.parameter_count( f ) )
		foreach p in std.refl.parameters( f )
			std.io.print( " {}:{}", p.name, std.refl.typename( p ) )
			if std.refl.is_mutable( p ) then
				std.io.print( " mutable=true" )
			endif
			if std.refl.is_readonly( p ) then
				std.io.print( " readonly=true" )
			endif
		next
		if std.refl.has_result( f ) then
			var result as std.refl.result_type( f )
			std.io.println( " -> {}", std.refl.typename( result ) )
		else
			std.io.println( " -> none" )
		endif
	next

	foreach m in std.refl.member_functions( Shape )
		foreach f in std.refl.overloads( m )
			std.io.print( "{} private={}", f.name, std.refl.is_private( f ) )
			foreach p in std.refl.parameters( f )
				var argument as std.refl.typeof( p )
				std.io.print( " {}:{}", p.name, std.refl.typename( argument ) )
			next
			std.io.println( " -> {}", std.refl.typename( std.refl.result_type( f ) ) )
		next
	next

	foreach f in std.refl.overloads( Keep )
		std.io.print( "generic" )
		foreach p in std.refl.parameters( f )
			if std.refl.has_type( p ) then
				std.io.print( " {}:{}", p.name, std.refl.typename( p ) )
			else
				std.io.print( " {}:?", p.name )
			endif
		next
		std.io.println( )
	next

	foreach f in std.refl.overloads( Half )
		std.io.println( "inferred {} {}", std.refl.typename( std.refl.result_type( f ) ), 42 )
	next

	foreach c in std.refl.constructors( Shape )
		foreach tag in std.refl.annotations( c, Tag )
			std.io.println( "tagged: {}", tag.text )
		next
	next
	return 0
endfunction
