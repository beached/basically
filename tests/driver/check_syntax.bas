' Each declaration marked below has a syntax error, and --check finds the first
' in each.  Nothing else is wrong with the syntax, and nothing is checked

function BadExpression()
	var a = 1 +
	var b = )
endfunction

class Holder
	var x as Int64

	function BadMethod()
		var c = (
	endfunction

	function Fine() as Int64
		return x
	endfunction
endclass

function MissingEndIf( n as Int64 )
	if n > 0 then
		_ = n
endfunction

namespace Tools
	function BadInNamespace()
		var d = ]
	endfunction

	function AlsoBad()
		var e = * 2
	endfunction
endnamespace

private function BadPrivate()
	for
	next
endfunction

var global_variable = 1

function MissingEndFunction()
	_ = 1

function AfterMissing()
	var f = }
endfunction

' Not checked, as there are syntax errors
function Main()
	_ = not_declared
endfunction
