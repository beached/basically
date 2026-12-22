' EXPECT: exit 0
' OUTPUT: x86_64 linux
' OUTPUT: this target
' OUTPUT: 64-bit Linux
' OUTPUT: debug off
' OUTPUT: 8 bytes
' OUTPUT: x86_64!
' An IF or SWITCH on constants is decided when compiling.  Both branches are
' checked, and only the one taken is generated.  The test runs on x86-64 Linux
const debug = false
const word_size = 8
const name = "x86_64"

function Describe( ) as String
	switch std.target.os
	case "linux"
		return "64-bit Linux"
	case "macos"
		return "macOS"
	default
		return "another system"
	endswitch
endfunction

function Main( args as String[] ) as Int32
	std.io.PrintLn( std.target.arch + " " + std.target.os )
	if std.target.arch = "x86_64" and std.target.os = "linux" then
		std.io.PrintLn( "this target" )
	elseif std.target.arch = "aarch64" then
		std.io.PrintLn( "AArch64" )
	else
		std.io.PrintLn( "another target" )
	endif
	std.io.PrintLn( Describe( ) )
	if debug then
		std.io.PrintLn( "debug on" )
	else
		std.io.PrintLn( "debug off" )
	endif
	switch word_size
	case 4
		std.io.PrintLn( "4 bytes" )
	case 8 to 16
		std.io.PrintLn( "8 bytes" )
	endswitch
	var text = name
	text = text + "!"
	std.io.PrintLn( text )
	return 0
endfunction
