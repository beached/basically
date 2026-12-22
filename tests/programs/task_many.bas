' EXPECT: exit 0
' OUTPUT: 1220 360 220
' OUTPUT: 1024
' Many tasks at once: errors, detached and dropped tasks, tasks that wait for tasks
const words = { "naïve", "café", "日本語" }
const title = "Grüße"
function Work( n as Int64 ) as String
	if n % 5 = 0 then
		throw "bad " + n as String
	endif
	if n % 7 = 0 then
		throw n
	endif
	return title + words[n % 3] + title.Size( ) as String + words[n % 3].Size( ) as String
endfunction
function Tree( depth as Int64 ) as Int64
	if depth = 0 then
		return 1
	endif
	var left = std.task.Run( function( ) Tree( depth - 1 ) )
	var right = std.task.Run( function( ) Tree( depth - 1 ) )
	if depth = 3 then
		var unused = std.task.Run( function( ) Tree( depth - 1 ) )
	endif
	return std.task.Wait( left ) + std.task.Wait( right )
endfunction
function Main( args as String[] ) as Int32
	var good = 0
	var texts = 0
	var numbers = 0
	for round = 0 to 20
		var tasks as Task( of String )[]
		for i = 0 to 100
			tasks.Append( std.task.Run( function( ) Work( i ) ) )
			if i % 10 = 3 then
				std.task.Detach( std.task.Run( function( ) Work( i ) ) )
			endif
		next
		for i = 0 to 90
			try
				var text = std.task.Wait( tasks.Pop( ) )
				good = good + 1
			catch( e as String )
				texts = texts + 1
			catch( e as Int64 )
				numbers = numbers + 1
			endtry
		next
	next
	std.io.PrintLn( good as String + " " + texts as String + " " + numbers as String )
	std.io.PrintLn( Tree( 10 ) as String )
	return 0
endfunction
