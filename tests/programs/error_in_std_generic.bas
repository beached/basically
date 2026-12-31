' EXPECT: error Task is in std: write std.Task
import std.task

function Main( _ as String[] ) as Int32
	var v as Task( of Int64 )[]
	_ = v
	return 0
endfunction
