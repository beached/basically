' EXPECT: exit 0
' OUTPUT: done
' This program's file, the room on a file system, and the standard places.  A
' line is printed for what is wrong
import std.fs

declare function setenv lib "c" ( name as std.CString, value as std.CString, overwrite as Int32 ) as Int32
declare function unsetenv lib "c" ( name as std.CString ) as Int32

function Check( what as String, good as Boolean )
	if not good then
		std.io.println( "wrong: {}", what )
	endif
endfunction

unsafe function Set( name as String, value as String )
	_ = setenv( name, value, 1 as Int32 )
endfunction

unsafe function Program( )
	var path = std.fs.application_path( )
	Check( "a file", path.is_absolute( ) and std.fs.is_file( path ) )
	Check( "its parts", std.fs.application_directory( ).join( std.fs.application_name( ) ) = path )
	Check( "not empty", std.fs.application_name( ).to_string( ) <> "" )
endfunction

unsafe function Space( )
	var info = std.fs.get_space_info( "." )
	Check( "room", info.capacity > 0 and info.available >= 0 and info.available <= info.free and info.free <= info.capacity )
	var refused = false
	try
		_ = std.fs.get_space_info( "basically_no_such_name" )
	catch( e as std.fs.FileSystemError )
		refused = e.kind = std.fs.FileSystemErrorKind.not_found and e.operation = std.fs.FileSystemOperation.get_space
	endtry
	Check( "of none", refused )
endfunction

unsafe function Places( )
	Set( "HOME", "/home/someone" )
	foreach name in { "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_STATE_HOME", "TMPDIR" }
		_ = unsetenv( name )
	next
	Check( "home", std.fs.home_directory( ).to_string( ) = "/home/someone" )
	Check( "config", std.fs.user_config_directory( ).to_string( ) = "/home/someone/.config" )
	Check( "data", std.fs.user_data_directory( ).to_string( ) = "/home/someone/.local/share" )
	Check( "cache", std.fs.user_cache_directory( ).to_string( ) = "/home/someone/.cache" )
	Check( "state", std.fs.user_state_directory( ).to_string( ) = "/home/someone/.local/state" )
	Check( "temporary", std.fs.temp_directory_path( ).to_string( ) = "/tmp" )

	Set( "XDG_CONFIG_HOME", "/c" )
	Set( "XDG_DATA_HOME", "/d" )
	Set( "XDG_CACHE_HOME", "/e" )
	Set( "XDG_STATE_HOME", "/f" )
	Set( "TMPDIR", "/t" )
	Check( "set", std.fs.user_config_directory( ).to_string( ) = "/c" and std.fs.user_data_directory( ).to_string( ) = "/d" )
	Check( "set too", std.fs.user_cache_directory( ).to_string( ) = "/e" and std.fs.user_state_directory( ).to_string( ) = "/f" and std.fs.temp_directory_path( ).to_string( ) = "/t" )

	Set( "XDG_CONFIG_HOME", "relative" )
	Set( "TMPDIR", "" )
	Check( "what has no root is not used", std.fs.user_config_directory( ).to_string( ) = "/home/someone/.config" and std.fs.temp_directory_path( ).to_string( ) = "/tmp" )

	_ = unsetenv( "HOME" )
	Check( "home without HOME", std.fs.home_directory( ).is_absolute( ) )
endfunction

unsafe function Main( ) as Int32
	Program( )
	Space( )
	Places( )
	std.io.println( "done" )
	return 0
endfunction
