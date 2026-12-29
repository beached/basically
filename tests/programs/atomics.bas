' EXPECT: exit 0
' FLAGS: --allow-reserved
' OUTPUT: variable 5 5 7 10 6 6
' OUTPUT: exchange true 20 false 20 20
' OUTPUT: unsigned 250 4 65530
' OUTPUT: handle 1 2 5 9 7 100 true false 200
' OUTPUT: class 3 3 8 6 true 9
' OUTPUT: runtime 11 12

unsafe function Variable( )
	var value = 5
	var loaded = __AtomicLoad( value, __LoadOrder.acquire )
	var added = __AtomicFetchAdd( value, 2, __MemoryOrder.relaxed )
	var after = __AtomicLoad( value, __LoadOrder.seq_cst )
	__AtomicStore( value, 10, __StoreOrder.release )
	var stored = value
	_ = __AtomicFetchSub( value, 3, __MemoryOrder.acq_rel )
	_ = __AtomicExchange( value, 6, __MemoryOrder.seq_cst )
	std.io.dumpln( " ", "variable", loaded, added, after, stored, value, __AtomicFetchOr( value, 1, __MemoryOrder.relaxed ) )
endfunction

unsafe function Exchanges( )
	var value = 10
	var expected = 10
	var swapped = __AtomicCompareExchange( value, expected, 20, __MemoryOrder.acq_rel, __LoadOrder.acquire )
	var now = value
	expected = 11
	var again = __AtomicCompareExchange( value, expected, 30, __MemoryOrder.seq_cst, __LoadOrder.relaxed )
	std.io.dumpln( " ", "exchange", swapped, now, again, expected, value )
endfunction

unsafe function Unsigned( )
	var byte = 250 as UInt8
	var was = __AtomicFetchAdd( byte, 10 as UInt8, __MemoryOrder.relaxed )
	var word = 0 as UInt16
	_ = __AtomicFetchSub( word, 6 as UInt16, __MemoryOrder.relaxed )
	std.io.dumpln( " ", "unsigned", was, byte, word )
endfunction

unsafe function AtHandle( )
	var memory = { 1, 100 } as Int64[]
	var at = std.sys.to_handle( std.sys.address( memory ) )
	var first = __AtomicFetchAddAt( at, 1, __MemoryOrder.acq_rel )
	var second = __AtomicLoadAt( Int64, at, __LoadOrder.acquire )
	__AtomicStoreAt( at, 5, __StoreOrder.release )
	var third = __AtomicExchangeAt( at, 9, __MemoryOrder.seq_cst )
	_ = __AtomicFetchSubAt( at, 2, __MemoryOrder.relaxed )
	var fourth = __AtomicLoadAt( Int64, at, __LoadOrder.relaxed )
	var second_at = std.sys.offset( at, 8 )
	var expected = 100
	var fifth = __AtomicLoadAt( Int64, second_at, __LoadOrder.relaxed )
	var swapped = __AtomicCompareExchangeAt( second_at, expected, 200, __MemoryOrder.seq_cst, __LoadOrder.seq_cst )
	var weak = __AtomicCompareExchangeWeakAt( second_at, expected, 300, __MemoryOrder.relaxed, __LoadOrder.relaxed )
	std.io.dumpln( " ", "handle", first, second, third, __AtomicFetchOrAt( at, 0, __MemoryOrder.relaxed ) + 2, fourth, fifth, swapped, weak, memory[1] )
endfunction

unsafe function InClass( )
	var counter = __Atomic( of Int64 )( 3 )
	var loaded = counter.load( __LoadOrder.acquire )
	var was = counter.fetch_add( 5, __MemoryOrder.relaxed )
	var added = counter.load( __LoadOrder.relaxed )
	_ = counter.fetch_sub( 2, __MemoryOrder.relaxed )
	var old = counter.exchange( 7, __MemoryOrder.acq_rel )
	var expected = 7
	var swapped = counter.compare_exchange( expected, 9, __MemoryOrder.seq_cst, __LoadOrder.acquire )
	std.io.dumpln( " ", "class", loaded, was, added, old, swapped, counter.load( __LoadOrder.seq_cst ) )
endfunction

' Orders that are only known when running
unsafe function Runtime( load as __LoadOrder, store as __StoreOrder )
	var value = 11
	var loaded = __AtomicLoad( value, load )
	__AtomicStore( value, 12, store )
	std.io.dumpln( " ", "runtime", loaded, value )
endfunction

unsafe function Main( ) as Int32
	Variable( )
	Exchanges( )
	Unsigned( )
	AtHandle( )
	InClass( )
	Runtime( __LoadOrder.relaxed, __StoreOrder.relaxed )
	return 0
endfunction
