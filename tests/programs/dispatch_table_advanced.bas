' EXPECT: exit 0
' OUTPUT: 10 20 -1 -1
' OUTPUT: 103
' OUTPUT: 7
' OUTPUT: caught:bad op
' OUTPUT: caught:loop boom
' OUTPUT: 26
' OUTPUT: 101 202
' OUTPUT: 15 4.5 14
' OUTPUT: 42
' OUTPUT: 100 200

' 1. std.make_dispatch_table_with_default (standalone + loop)
function StandaloneDefault( op as Int64 ) as Int64
	var d = std.make_dispatch_table_with_default(
		macro( ) as Int64
			return -1
		endmacro,
		macro( ) as Int64
			return 10
		endmacro,
		macro( ) as Int64
			return 20
		endmacro
	)
	return d( op )
endfunction

function LoopWithDefault( code as UInt8[] ) as Int64
	var pc = 0
	var acc = 0
	var d = std.make_dispatch_table_with_default(
		macro( ) as Boolean
			' Unknown opcode: add 100 and halt
			acc = acc + 100
			return false
		endmacro,
		macro( ) as Boolean
			acc = acc + 1
			pc = pc + 1
			return true
		endmacro,
		macro( ) as Boolean
			acc = acc + 2
			pc = pc + 1
			return true
		endmacro
	)
	while d( code[pc] )
	wend
	return acc
endfunction

' 2. Class method capturing self
class VM
	var pc = 0
	var acc = 0

	function Run( code as UInt8[] ) as Int64
		var d = std.make_dispatch_table(
			macro( ) as Boolean
				self.acc = self.acc + 3
				self.pc = self.pc + 1
				return true
			endmacro,
			macro( ) as Boolean
				self.acc = self.acc + 4
				self.pc = self.pc + 1
				return true
			endmacro,
			macro( ) as Boolean
				return false
			endmacro
		)
		while d( code[self.pc] )
		wend
		return self.acc
	endfunction
endclass

' 3. Exceptions (try/catch/throw) with local Strings for RAII cleanup
function ThrowStandalone( op as Int64 ) as String
	var d = std.make_dispatch_table(
		macro( ) as String
			return "ok"
		endmacro,
		macro( ) as String
			var msg = "bad " + "op"
			throw msg
		endmacro
	)
	try
		return d( op )
	catch( e as String )
		return "caught:" + e
	endtry
endfunction

function ThrowInLoop( code as UInt8[] ) as String
	var pc = 0
	var d = std.make_dispatch_table(
		macro( ) as Boolean
			var tmp = "step" + pc as String
			if tmp.size( ) > 0 then
				pc = pc + 1
			endif
			return true
		endmacro,
		macro( ) as Boolean
			var err = "loop " + "boom"
			throw err
		endmacro
	)
	try
		while d( code[pc] )
		wend
		return "done"
	catch( e as String )
		return "caught:" + e
	endtry
endfunction

' 4. Nested dispatch loops
function NestedLoops( outer_code as UInt8[], inner_code as UInt8[] ) as Int64
	var opc = 0
	var acc = 0
	var d_outer = std.make_dispatch_table(
		macro( ) as Boolean
			acc = acc + 1
			opc = opc + 1
			return true
		endmacro,
		macro( ) as Boolean
			var ipc = 0
			var d_inner = std.make_dispatch_table(
				macro( ) as Boolean
					acc = acc + 5
					ipc = ipc + 1
					return true
				endmacro,
				macro( ) as Boolean
					acc = acc + 10
					ipc = ipc + 1
					return true
				endmacro,
				macro( ) as Boolean
					return false
				endmacro
			)
			while d_inner( inner_code[ipc] )
			wend
			opc = opc + 1
			return true
		endmacro,
		macro( ) as Boolean
			return false
		endmacro
	)
	while d_outer( outer_code[opc] )
	wend
	return acc
endfunction

' 5. Dispatch table inside a named MACRO expanded at multiple call sites
macro DispatchStep( op as Int64, base as Int64 ) as Int64
	var d = std.make_dispatch_table(
		macro( ) as Int64
			return base + 1
		endmacro,
		macro( ) as Int64
			return base + 2
		endmacro
	)
	return d( op )
endmacro

function MacroCallerA( op as Int64 ) as Int64
	return DispatchStep( op, 100 )
endfunction

function MacroCallerB( op as Int64 ) as Int64
	return DispatchStep( op, 200 )
endfunction

' 6. Generic/untyped macro handlers + Int32->Int64 widening
function GenericAndWidening( )
	var d = std.make_dispatch_table(
		macro( x, y )
			return x + y
		endmacro,
		macro( x, y )
			return x * y
		endmacro
	)
	var i = d( 0, 10, 5 )
	var f = d( 1, 1.5, 3.0 )
	var d_wide = std.make_dispatch_table(
		macro( x as Int64, y as Int64 ) as Int64
			return x + y
		endmacro
	)
	var small = 4 as Int32
	var w = d_wide( 0, small, 10 )
	std.io.println( "{} {} {}", i, f, w )
endfunction

' 7. Passing dispatch table to a non-escaping helper function
function StepHelper( d, op as Int64 ) as Int64
	return d( op )
endfunction

function PassToHelper( ) as Int64
	var base = 40
	var d = std.make_dispatch_table(
		macro( ) as Int64
			return base + 2
		endmacro
	)
	return StepHelper( d, 0 )
endfunction

' 8. Implicit user-defined operator as conversion when all handlers agree
class Meters
	var n as Int64
	function Meters( v as Int64 )
		n = v
	endfunction
	implicit operator as Int64
		return n
	endoperator
endclass

function ImplicitConvertAgree( op as Int64, m as Meters ) as Int64
	var d = std.make_dispatch_table(
		macro( x as Int64 ) as Int64
			return x * 10
		endmacro,
		macro( x as Int64 ) as Int64
			return x * 20
		endmacro
	)
	return d( op, m )
endfunction

function Main( ) as Int32
	std.io.println( "{} {} {} {}", StandaloneDefault( 0 ), StandaloneDefault( 1 ), StandaloneDefault( -5 ), StandaloneDefault( 99 ) )
	var def_code = { 0 as UInt8, 1 as UInt8, 77 as UInt8 }
	std.io.println( "{}", LoopWithDefault( def_code ) )
	var vm as VM
	var vm_code = { 0 as UInt8, 1 as UInt8, 2 as UInt8 }
	std.io.println( "{}", vm.Run( vm_code ) )
	std.io.println( "{}", ThrowStandalone( 1 ) )
	var throw_code = { 0 as UInt8, 0 as UInt8, 1 as UInt8 }
	std.io.println( "{}", ThrowInLoop( throw_code ) )
	var o_code = { 0 as UInt8, 1 as UInt8, 2 as UInt8 }
	var i_code = { 0 as UInt8, 1 as UInt8, 1 as UInt8, 2 as UInt8 }
	std.io.println( "{}", NestedLoops( o_code, i_code ) )
	std.io.println( "{} {}", MacroCallerA( 0 ), MacroCallerB( 1 ) )
	GenericAndWidening( )
	std.io.println( "{}", PassToHelper( ) )
	std.io.println( "{} {}", ImplicitConvertAgree( 0, Meters( 10 ) ), ImplicitConvertAgree( 1, Meters( 10 ) ) )
	return 0
endfunction
