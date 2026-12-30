' The global and thread local words, for tests/word_slots/main.bas
namespace std.slot_probe
	declare function shared_word intrinsic "global_slot" ( ) as Handle
	declare function other_word intrinsic "global_slot" ( ) as Handle
	declare function thread_word intrinsic "tls_slot" ( ) as Handle

	unsafe function add( amount as Int64 )
		_ = __AtomicFetchAddAt( shared_word( ), amount, __MemoryOrder.relaxed )
	endfunction

	unsafe function total( ) as Int64
		return __AtomicLoadAt( Int64, shared_word( ), __LoadOrder.relaxed )
	endfunction

	unsafe function other( ) as Int64
		return __AtomicLoadAt( Int64, other_word( ), __LoadOrder.relaxed )
	endfunction

	unsafe function set_mine( value as Int64 )
		copy_to_handle( { value } as Int64[], thread_word( ) )
	endfunction

	unsafe function mine( ) as Int64
		var value as Int64[]
		copy_from_handle( thread_word( ), 1, value )
		return value[0]
	endfunction
endnamespace
