' EXPECT: exit 0
' An operator can be used in any file of a library that declares it, whatever
' the files' names are
import operator_order

function Main( ) as Int32
	if operator_order.sum( ) <> 6 then
		return 1
	endif
	return 0
endfunction
