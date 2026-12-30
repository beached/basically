' EXPECT: exit 0
' Newlines are allowed inside parameter lists of functions, macros,
' operators, lambdas, declarations, and generic type parameter lists

declare function Max32 intrinsic "llvm.smax.i32" (
	a as Int32,
	b as Int32
) as Int32

function Empty(
) as Int32
	return 7
endfunction

function AddWithDefaults(
	' first parameter
	a as Int32,

	b as Int32 = 10,
	c as Int32 = 20
) as Int32
	return a + b + c
endfunction

function LeadingComma(
	a as Int32
	, b as Int32 mutable
)
	b = b + a
endfunction

function SumPack(
	first as Int32,
	...rest
) as Int32
	var total = first
	foreach v in rest
		total = total + v
	next
	return total
endfunction

function MakeZero(
	T as Type const
) as T
	var v as T
	return v
endfunction

function Pick( of
	T,
	U
)(
	a as T,
	_ as U
) as T
	return a
endfunction

macro DoubleSum(
	x as Int32,
	y as Int32
) as Int32
	return ( x + y ) * 2
endmacro

class Pair( of
	First,
	Second
)
	private var first as First
	private var second as Second

	invariant(
		true
	)

	public function Pair(
		a as First,
		b as Second
	)
		first = a
		second = b
	endfunction

	public function Combine(
		extra as First
	) as First
		pre(
			extra >= 0
		)
		return first + extra
	endfunction

	public operator ()(
		scale as First
	) as First
		return first * scale
	endoperator
endclass

operator ADD_PAIR(
	a as Int32,
	b as Int32
) as Int32
	return a + b
endoperator

unsafe function SafeMax(
	a as Int32,
	b as Int32
) as Int32
	return Max32( a, b )
endfunction

function Main( ) as Int32
	if Empty( ) <> 7 then
		return 1
	endif
	if AddWithDefaults( 5i32 ) <> 35 then
		return 2
	endif
	if AddWithDefaults( 1i32, 2i32, 3i32 ) <> 6 then
		return 3
	endif
	var acc = 4i32
	LeadingComma( 6i32, acc )
	if acc <> 10 then
		return 4
	endif
	if SumPack( 1i32, 2i32, 3i32, 4i32 ) <> 10 then
		return 5
	endif
	if MakeZero( Int32 ) <> 0 then
		return 6
	endif
	if Pick( 9i32, "hi" ) <> 9 then
		return 7
	endif
	if DoubleSum( 3i32, 4i32 ) <> 14 then
		return 8
	endif
	var p = Pair( of Int32, String )( 5i32, "ok" )
	if p.Combine( 3i32 ) <> 8 then
		return 9
	endif
	if p( 4i32 ) <> 20 then
		return 10
	endif
	if ( 2i32 ADD_PAIR 3i32 ) <> 5 then
		return 11
	endif
	if SafeMax( 3i32, 8i32 ) <> 8 then
		return 12
	endif

	var one_line = function(
		x as Int32,
		y as Int32
	) x * y
	if one_line( 3i32, 4i32 ) <> 12 then
		return 13
	endif

	var multi_line = function(
		x as Int32,
		y as Int32
	) as Int32
		return x - y
	endfunction
	if multi_line( 10i32, 3i32 ) <> 7 then
		return 14
	endif

	' Multi-line call arguments, array literals, bracketed expressions, indexing
	var arr = {
		' first
		Int32(
			1 +
			2
		),
		' second
		Int32(
			4
			+ 5
		)
	} as Int32[const
		2
	]
	if arr[
		0
	] <> 3 or arr[
		1
	] <> 9 then
		return 15
	endif

	var call_result = AddWithDefaults(
		arr[
			0
		],
		arr[
			1
		],
		(
			2i32 +
			3i32
		)
	)
	if call_result <> 17 then
		return 16
	endif

	var apply_fn = function( f, v as Int32 ) as Int32
		return f( v )
	endfunction
	var applied_multi = apply_fn(
		function( x as Int32 ) as Int32
			return x + 1
		endfunction,
		41i32
	)
	if applied_multi <> 42 then
		return 17
	endif

	var applied_single = apply_fn(
		function( x as Int32 ) x * 2,
		21i32
	)
	if applied_single <> 42 then
		return 18
	endif

	return 0
endfunction
