' EXPECT: exit 0
' OUTPUT: 5
' OUTPUT: 5
' OUTPUT: 70
' OUTPUT: 15
' OUTPUT: add:10:5
' OUTPUT: 12
' OUTPUT: 1 10 20 35

enum Op as UInt8
	Inc = 0
	Dec = 1
	Add2 = 2
	Halt = 3
endenum

function RunVoidLoop( code as UInt8[] ) as Int64
	var pc = 0
	var acc = 0
	var running = true
	var d = std.make_dispatch_table(
		macro( )
			' Early return exits only this handler, not the loop
			var tag = "inc" + pc as String
			if tag.size( ) > 0 then
				acc = acc + 1
				pc = pc + 1
				return
			endif
			acc = -999
		endmacro,
		macro( )
			acc = acc - 1
			pc = pc + 1
		endmacro,
		macro( )
			acc = acc + 2
			pc = pc + 1
		endmacro,
		macro( )
			running = false
		endmacro
	)
	while running
		d( code[pc] & ( 3 as UInt8 ) )
	wend
	return acc
endfunction

function RunBoolLoop( code as Op[] ) as Int64
	var pc = 0
	var acc = 0
	var d = std.make_dispatch_table(
		macro( ) as Boolean
			acc = acc + 1
			pc = pc + 1
			return true
		endmacro,
		macro( ) as Boolean
			acc = acc - 1
			pc = pc + 1
			return true
		endmacro,
		macro( ) as Boolean
			acc = acc + 2
			pc = pc + 1
			return true
		endmacro,
		macro( ) as Boolean
			return false
		endmacro
	)
	while d( code[pc] )
	wend
	return acc
endfunction

function Calc( op as Int64, a as Int64, b as Int64 ) as Int64
	var d = std.make_dispatch_table(
		macro( x as Int64, y as Int64 ) as Int64
			return x + y
		endmacro,
		macro( x as Int64, y as Int64 ) as Int64
			return x - y
		endmacro,
		macro( x as Int64, y as Int64 ) as Int64
			return x * y
		endmacro
	)
	return d( op, a, b )
endfunction

function Mutate( op as Int64, total as Int64 mutable, delta as Int64 )
	var d = std.make_dispatch_table(
		macro( t as Int64 mutable, v as Int64 )
			t = t + v
		endmacro,
		macro( t as Int64 mutable, v as Int64 )
			t = t - v
		endmacro
	)
	d( op, total, delta )
endfunction

function FormatOp( op as Int64, a as Int64, b as Int64 ) as String
	var d = std.make_dispatch_table(
		macro( x as Int64, y as Int64 ) as String
			return "add:" + x as String + ":" + y as String
		endmacro,
		macro( x as Int64, y as Int64 ) as String
			return "sub:" + x as String + ":" + y as String
		endmacro
	)
	return d( op, a, b )
endfunction

function LocalMacroVar( ) as Int64
	var total = 10
	var bump = macro( )
		total = total + 2
	endmacro
	var d = std.make_dispatch_table( bump )
	d( 0 )
	return total
endfunction

function NestedDispatch( op as Int64, sub_op as Int64 ) as Int64
	var acc = 0
	var inner = std.make_dispatch_table(
		macro( )
			acc = acc + 10
		endmacro,
		macro( )
			acc = acc + 20
		endmacro
	)
	var outer = std.make_dispatch_table(
		macro( )
			acc = acc + 1
		endmacro,
		macro( )
			inner( sub_op )
		endmacro,
		macro( )
			' Inner dispatch table created directly inside an outer handler
			var local_inner = std.make_dispatch_table(
				macro( )
					acc = acc + 30
				endmacro,
				macro( )
					acc = acc + 35
				endmacro
			)
			local_inner( sub_op )
		endmacro
	)
	outer( op )
	return acc
endfunction

function Main( ) as Int32
	var code = { 0 as UInt8, 0 as UInt8, 2 as UInt8, 1 as UInt8, 2 as UInt8, 3 as UInt8 }
	std.io.println( "{}", RunVoidLoop( code ) )
	var ops = { Op.Inc, Op.Inc, Op.Add2, Op.Dec, Op.Add2, Op.Halt }
	std.io.println( "{}", RunBoolLoop( ops ) )
	std.io.println( "{}", Calc( 0, 10, 5 ) + Calc( 1, 10, 5 ) + Calc( 2, 10, 5 ) )
	var total = 10
	Mutate( 0, total, 8 )
	Mutate( 1, total, 3 )
	std.io.println( "{}", total )
	std.io.println( "{}", FormatOp( 0, 10, 5 ) )
	std.io.println( "{}", LocalMacroVar( ) )
	std.io.println( "{} {} {} {}", NestedDispatch( 0, 0 ), NestedDispatch( 1, 0 ), NestedDispatch( 1, 1 ), NestedDispatch( 2, 1 ) )
	return 0
endfunction
