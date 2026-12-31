' ----------------------------------------------------------------------------
' Published lists
' ----------------------------------------------------------------------------
' A list that threads share and only ever add to, for the standard library's
' caches.  Its head is a word that starts as null, such as a global_slot, and
' no lock is needed: a node is complete before it is added at the head, and
' after that it never changes or goes away.  So a thread can read what it finds
' for as long as it likes, with __BorrowAt
'
' To add what is not there yet: __ListFirst, look through the nodes, make one
' with __ListNode, and __ListPush it.  When the push fails, others have added
' nodes, so look through those before pushing again, and __ListDiscard the node
' when one of them has the same
'
' A node is a Handle to the next one, and then the value, which cannot need
' more than 16 bytes of alignment

' The newest node, or null when the list is empty
unsafe function __ListFirst( head as Handle ) as Handle
	return __AtomicLoadAt( Handle, head, __LoadOrder.acquire )
endfunction

' The node after this one, or null when it is the last
unsafe function __ListNext( node as Handle ) as Handle
	return __AtomicLoadAt( Handle, node, __LoadOrder.relaxed )
endfunction

' Where a node's value is
unsafe function __ListValue( node as Handle ) as Handle
	return std.sys.offset( node, 16 )
endfunction

' A node that no list has yet, holding the value
unsafe function __ListNode( of T )( value as T ) as Handle
	when std.refl.alignof( T ) > 16 then
		std.compile_error( "A published list cannot hold a type that needs more than 16 bytes of alignment" )
	endwhen
	var node = __Malloc( 16 + std.refl.sizeof( T ) as UInt64 )
	std.ensure( not std.is_null( node ), "Out of memory" )
	__MoveToHandle( __ListValue( node ), value )
	return node
endfunction

' Adds the node at the head, when the newest node is still first.  Otherwise
' first is given the newest node, and the list is unchanged
unsafe function __ListPush( head as Handle, node as Handle, first as Handle mutable ) as Boolean
	__AtomicStoreAt( node, first, __StoreOrder.relaxed )
	return __AtomicCompareExchangeAt( head, first, node, __MemoryOrder.acq_rel, __LoadOrder.acquire )
endfunction

' Destroys a node that no list has
unsafe function __ListDiscard( T as Type const, node as Handle )
	_ = __MoveFromHandle( T, __ListValue( node ) )
	__Free( node )
endfunction
