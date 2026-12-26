' EXPECT: exit 0

class CacheLine layout c align( 64 )
	var tag as UInt8
	var value as Int64

	function CacheLine( )
		tag = 0 as UInt8
		value = 0
	endfunction

	function CacheLine( t as UInt8, v as Int64 )
		tag = t
		value = v
	endfunction
endclass

class CompilerAligned align( 64 )
	var tag as UInt8
	var payload as UInt8[const 16]
endclass

class MemberAligned layout c
	var a as UInt8
	var b as UInt8[const 16] align( 64 )
	var c as UInt8

	function MemberAligned( )
		a = 1 as UInt8
		c = 2 as UInt8
	endfunction
endclass

class GenericAligned( of N as Int64 const ) layout c align( N )
	var x as UInt8

	function GenericAligned( )
		x = 7 as UInt8
	endfunction
endclass

const aligned_table align( 64 ) = { 10, 20, 30, 40 } as Int64[const 4]
const aligned_obj align( 128 ) = CacheLine( 5 as UInt8, 99 )

unsafe function Main( ) as Int32
	if std.refl.alignof( CacheLine ) <> 64 then
		return 1
	endif
	if std.refl.alignof( MemberAligned ) <> 64 then
		return 2
	endif
	if std.refl.alignof( GenericAligned( of 128 ) ) <> 128 then
		return 3
	endif
	if std.refl.alignof( aligned_table ) <> 64 then
		return 4
	endif
	if std.refl.alignof( aligned_obj ) <> 128 then
		return 5
	endif

	' Runtime address checks on const globals
	if std.sys.address( std.sys.handle_of( aligned_table ) ) % 64 <> 0 then
		return 6
	endif
	if aligned_table[2] <> 30 then
		return 7
	endif
	if aligned_obj.tag <> 5 or aligned_obj.value <> 99 then
		return 8
	endif

	' Stack local of over-aligned class and fixed array of it
	var cl = CacheLine( 3 as UInt8, 42 )
	var cl_arr as CacheLine[const 1]
	cl_arr[0] = cl
	if std.sys.address( std.sys.handle_of( cl_arr ) ) % 64 <> 0 then
		return 9
	endif
	var arr as CacheLine[const 4]
	if std.sys.address( std.sys.handle_of( arr ) ) % 64 <> 0 then
		return 10
	endif
	if std.refl.alignof( CompilerAligned ) <> 64 then
		return 11
	endif
	var ca as CompilerAligned
	if std.sys.address( std.sys.handle_of( ca.payload ) ) % 64 <> 0 then
		return 12
	endif

	' Member alignment inside layout c class
	var ma = MemberAligned( )
	if std.refl.alignof( ma.b ) <> 64 then
		return 13
	endif
	if std.sys.address( std.sys.handle_of( ma.b ) ) % 64 <> 0 then
		return 14
	endif

	' Heap array of over-aligned class automatically uses aligned_alloc
	var dyn = CacheLine[4]
	if std.refl.alignof( dyn ) < 64 then
		return 15
	endif
	if std.sys.address( std.sys.handle_of( dyn ) ) % 64 <> 0 then
		return 16
	endif

	' Generic aligned class
	var ga as GenericAligned( of 128 )[const 2]
	if std.sys.address( std.sys.handle_of( ga ) ) % 128 <> 0 then
		return 17
	endif
	return 0
endfunction
