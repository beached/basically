' EXPECT: exit 0
function MakeMessage( calls as Int32 mutable ) as String
	calls += 1
	return "should not run"
endfunction

function CountCall( calls as Int32 mutable ) as Int32
	calls += 1
	return 52
endfunction

function Main( args as String[] ) as Int32
	var cond_calls = 0 as Int32
	var msg_calls = 0 as Int32

	std.assert( CountCall( cond_calls ) = 52 )
	std.assert( CountCall( cond_calls ) = 52, MakeMessage( msg_calls ) )
	if std.target.is_debug then
		std.ensure( cond_calls = 2 )
	else
		std.ensure( cond_calls = 0 )
	endif
	std.ensure( msg_calls = 0 )

	var ensure_calls = 0 as Int32
	std.ensure( CountCall( ensure_calls ) = 52 )
	std.ensure( CountCall( ensure_calls ) = 52, MakeMessage( msg_calls ) )
	std.ensure( ensure_calls = 2 )
	std.ensure( msg_calls = 0 )

	std.ensure( args.size( ) >= 0, "args must exist" )
	std.assert( args.size( ) >= 0, "args must exist" )
	return 0
endfunction
