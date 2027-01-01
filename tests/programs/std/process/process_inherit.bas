' EXPECT: exit 0
' NATIVE ONLY
' OUTPUT: opened 2
' OUTPUT: close on exec 2
' A program that this one runs is not given the files that are open
declare function get_flags lib "c" alias "fcntl" ( fd as Int32, command as Int32, argument as Int32 ) as Int32

' F_GETFD, which gives -1 for a descriptor that is not open
unsafe function Flags( fd as Int64 ) as Int32
	return get_flags( fd as Int32, 1 as Int32, 0 as Int32 )
endfunction

unsafe function Main( ) as Int32
	var before as Boolean[]
	for fd = 0 to 64
		before.append( Flags( fd ) >= 0 as Int32 )
	next
	var path = "process_inherit.tmp"
	var written = std.io.open_write( path )
	var appended = std.io.open_append( path )
	var opened = 0
	var marked = 0
	for fd = 0 to 64
		var flags = Flags( fd )
		if not before[fd] and flags >= 0 as Int32 then
			opened = opened + 1
			' FD_CLOEXEC
			if flags = 1 as Int32 then
				marked = marked + 1
			endif
		endif
	next
	written.close( )
	appended.close( )
	std.io.delete_file( path )
	std.io.println( "opened {}", opened )
	std.io.println( "close on exec {}", marked )
	return 0
endfunction
