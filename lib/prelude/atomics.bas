' ----------------------------------------------------------------------------
' Atomics
' ----------------------------------------------------------------------------
' For the standard library.  They are unsafe, and shaped so that unsafe code of
' programs can be given them later.  They work on integers of up to 64 bits and
' Handles.  Loads and stores each have their own orders, so that one that does
' not fit cannot be written.  An order that is not known when compiling is
' seq_cst, which is always correct

' For a load, and for a compare exchange that fails, which only loads
enum __LoadOrder
	relaxed
	acquire
	seq_cst
endenum

enum __StoreOrder
	relaxed
	release
	seq_cst
endenum

' For what both loads and stores
enum __MemoryOrder
	relaxed
	acquire
	release
	acq_rel
	seq_cst
endenum

' On a variable, member or element
declare function __AtomicLoad intrinsic "atomic_load" ( place mutable, order as __LoadOrder )
declare function __AtomicStore intrinsic "atomic_store" ( place mutable, value, order as __StoreOrder )
declare function __AtomicExchange intrinsic "atomic_exchange" ( place mutable, value, order as __MemoryOrder )
' Stores desired when place has expected, and otherwise gives expected what
' place has.  The weak one can fail when it has
declare function __AtomicCompareExchange intrinsic "atomic_compare_exchange" ( place mutable, expected mutable, desired, success as __MemoryOrder, failure as __LoadOrder ) as Boolean
declare function __AtomicCompareExchangeWeak intrinsic "atomic_compare_exchange_weak" ( place mutable, expected mutable, desired, success as __MemoryOrder, failure as __LoadOrder ) as Boolean
' These give what was there before
declare function __AtomicFetchAdd intrinsic "atomic_fetch_add" ( place mutable, value, order as __MemoryOrder )
declare function __AtomicFetchSub intrinsic "atomic_fetch_sub" ( place mutable, value, order as __MemoryOrder )
declare function __AtomicFetchOr intrinsic "atomic_fetch_or" ( place mutable, value, order as __MemoryOrder )

' The same, on the memory at a Handle, which has to be aligned for the value
declare function __AtomicLoadAt intrinsic "atomic_load_at" ( T as Type const, at as Handle, order as __LoadOrder ) as T
declare function __AtomicStoreAt intrinsic "atomic_store_at" ( at as Handle, value, order as __StoreOrder )
declare function __AtomicExchangeAt intrinsic "atomic_exchange_at" ( at as Handle, value, order as __MemoryOrder )
declare function __AtomicCompareExchangeAt intrinsic "atomic_compare_exchange_at" ( at as Handle, expected mutable, desired, success as __MemoryOrder, failure as __LoadOrder ) as Boolean
declare function __AtomicCompareExchangeWeakAt intrinsic "atomic_compare_exchange_weak_at" ( at as Handle, expected mutable, desired, success as __MemoryOrder, failure as __LoadOrder ) as Boolean
declare function __AtomicFetchAddAt intrinsic "atomic_fetch_add_at" ( at as Handle, value, order as __MemoryOrder )
declare function __AtomicFetchSubAt intrinsic "atomic_fetch_sub_at" ( at as Handle, value, order as __MemoryOrder )
declare function __AtomicFetchOrAt intrinsic "atomic_fetch_or_at" ( at as Handle, value, order as __MemoryOrder )

' A value that threads read and write at the same time
class __Atomic( of T )
	private var value as T

	function __Atomic( )
	endfunction

	function __Atomic( value as T )
		self.value = value
	endfunction

	unsafe function load( order as __LoadOrder const ) as T
		return __AtomicLoad( value, order )
	endfunction

	unsafe function store( desired as T, order as __StoreOrder const )
		__AtomicStore( value, desired, order )
	endfunction

	unsafe function exchange( desired as T, order as __MemoryOrder const ) as T
		return __AtomicExchange( value, desired, order )
	endfunction

	unsafe function compare_exchange( expected as T mutable, desired as T, success as __MemoryOrder const, failure as __LoadOrder const ) as Boolean
		return __AtomicCompareExchange( value, expected, desired, success, failure )
	endfunction

	unsafe function compare_exchange_weak( expected as T mutable, desired as T, success as __MemoryOrder const, failure as __LoadOrder const ) as Boolean
		return __AtomicCompareExchangeWeak( value, expected, desired, success, failure )
	endfunction

	unsafe function fetch_add( amount as T, order as __MemoryOrder const ) as T
		return __AtomicFetchAdd( value, amount, order )
	endfunction

	unsafe function fetch_sub( amount as T, order as __MemoryOrder const ) as T
		return __AtomicFetchSub( value, amount, order )
	endfunction

	unsafe function fetch_or( bits as T, order as __MemoryOrder const ) as T
		return __AtomicFetchOr( value, bits, order )
	endfunction
endclass
