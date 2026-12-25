namespace math
	export class Vec2 layout c
		var x as Float64
		var y as Float64
	endclass

	export class Big layout c
		var a as Int64
		var b as Int64
		var c as Int64
		var d as Float64
	endclass

	export class Mixed layout c
		var i as Int32
		var f as Float32
		var d as Float64
	endclass

	export class Small3 layout c
		var a as UInt8
		var b as UInt8
		var c as UInt8
	endclass

	export class Quad layout c
		var v as Float32[const 4]
	endclass

	export class Bits layout union
		var f as Float32
		var u as UInt32
	endclass

	export enum Status as Int32
		Ok = 0
		Err = 1
	endenum

	export const VERSION = 3 as Int32
	export const PI_APPROX = 3.14159
	export const ENABLED = true
	export const DEFAULT_STATUS = Status.Ok

	private function internal_helper( x as Int32 ) as Int32
		return x + 1
	endfunction

	export function add( a as Int32, b as Int32 ) as Int32
		return internal_helper( a ) + b - 1
	endfunction

	export function custom_mul alias "my_mul" ( a as Int16, b as Int16 ) as Int32
		return a as Int32 * b as Int32
	endfunction

	export function add_vec2( a as Vec2 byvalue, b as Vec2 byvalue ) as Vec2
		var r as Vec2
		r.x = a.x + b.x
		r.y = a.y + b.y
		return r
	endfunction

	export function scale_vec2( v as Vec2 mutable, s as Float64 )
		v.x = v.x * s
		v.y = v.y * s
	endfunction

	export function dot_vec2( a as Vec2, b as Vec2 ) as Float64
		return a.x * b.x + a.y * b.y
	endfunction

	export function make_big( a as Int64 ) as Big
		var r as Big
		r.a = a
		r.b = a * 2
		r.c = a * 3
		r.d = a as Float64 / 2.0
		return r
	endfunction

	export function sum_big( v as Big byvalue ) as Int64
		return v.a + v.b + v.c + ( v.d * 2.0 ) as Int64
	endfunction

	export function make_mixed( i as Int32 ) as Mixed
		var r as Mixed
		r.i = i
		r.f = i as Float32 + 0.5 as Float32
		r.d = i as Float64 * 3.0
		return r
	endfunction

	export function sum_mixed( m as Mixed byvalue ) as Float64
		return m.i as Float64 + m.f as Float64 + m.d
	endfunction

	export function make_small3( a as UInt8 ) as Small3
		var r as Small3
		r.a = a
		r.b = a + 1 as UInt8
		r.c = a + 2 as UInt8
		return r
	endfunction

	export function sum_small3( s as Small3 byvalue ) as Int32
		return s.a as Int32 * 10000 + s.b as Int32 * 100 + s.c as Int32
	endfunction

	export function sum_fixed( values as Int32[const 4] ) as Int32
		return values[0] + values[1] + values[2] + values[3]
	endfunction

	export function inc_out( x as Int32 mutable )
		x = x + 1
	endfunction

	export function status_code( s as Status ) as Int32
		if s = Status.Ok then
			return 100
		endif
		return 200
	endfunction

	export function checked_div( a as Int32, b as Int32 ) as Int32
		Pre( b <> 0, "divisor must be non-zero" )
		return a / b
	endfunction

	export function cstr_len_opt( s as CStringView ) as Int64
		if s.is_null( ) then
			return -1
		endif
		return s.size( )
	endfunction

	export function cstr_first_byte( s as CStringView ) as Byte
		Pre( not s.is_null( ), "s must not be null" )
		Pre( not s.is_empty( ), "s must not be empty" )
		return s[0]
	endfunction

	export function sum_view( values as View( of Int32[] ) ) as Int64
		var total = 0 as Int64
		foreach v in values
			total = total + v as Int64
		next
		return total
	endfunction

	export function scale_view( values as MutableView( of Float64[] ), factor as Float64 )
		for i = 0 to values.size( )
			values[i] = values[i] * factor
		next
	endfunction

	export function sum_vec2_view( points as View( of Vec2[] ) ) as Vec2
		var acc as Vec2
		foreach p in points
			acc.x = acc.x + p.x
			acc.y = acc.y + p.y
		next
		return acc
	endfunction
endnamespace
