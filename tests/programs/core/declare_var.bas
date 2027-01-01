' EXPECT: exit 0
' OUTPUT: 1 true
' OUTPUT: true
namespace c
	declare var option_index lib "c" alias "optind" as Int32

	declare var opterr lib "c" as Int32
endnamespace

declare var standard_output lib "c" alias "stdout" as Handle

unsafe function Main( ) as Int32
	std.println( "{} {}", c.option_index, c.opterr = 1 )
	readonly var out = standard_output
	std.println( "{}", out = standard_output )
	return 0
endfunction
