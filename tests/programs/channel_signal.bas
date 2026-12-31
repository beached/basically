' EXPECT: exit 0
' NATIVE ONLY
' OUTPUT: interrupted
' Main waits for a channel that only a signal can end the wait for, which is
' not a deadlock
import std.channel
import std.signal
import std.task

' The shell's child sends the signal to this program, later
declare function system lib "c" ( command as std.CString ) as Int32

unsafe function Main( ) as Int32
	var shutdown = std.signal.shutdown( )
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	_ = system( "( sleep 0.3; kill -INT $PPID ) &" )
	try
		_ = receiver.receive( shutdown.token( ) )
	catch( _ as std.task.CancelledError )
		std.io.println( "interrupted" )
	endtry
	return 0
endfunction
