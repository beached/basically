' EXPECT: exit 0
' OUTPUT: 25920 60
' Tasks that finish while others are made to wait for them
function Maybe( n as Int64 ) as Int64
	if n % 9 = 0 then
		throw "no " + n as String
	endif
	return n
endfunction
function Main( args as String[] ) as Int32
	var total = 0
	var errors = 0
	for round = 0 to 60
		var tasks as Task( of Int64 )[]
		for i = 0 to 30
			var t = std.task.AndThen( std.task.Run( function( ) Maybe( i ) ), function( n ) n + 1 )
			tasks.Append( std.task.Recover( t, String, function( e ) e.Size( ) ) )
			var dropped = std.task.AndThen( std.task.Run( function( ) Maybe( i ) ), function( n ) n )
			std.task.Detach( std.task.AndThen( std.task.Run( function( ) i as String ), function( s ) s + "x" ) )
		next
		foreach n in std.task.Wait( std.task.All( tasks ) )
			total = total + n
		next
		var racers as Task( of Int64 )[]
		var some as Task( of Int64 )[]
		for i = 1 to 9
			racers.Append( std.task.Run( function( ) 7 ) )
			some.Append( std.task.Run( function( ) Maybe( i * 3 ) ) )
		next
		total = total + std.task.Wait( std.task.Race( racers ) )
		try
			total = total + std.task.Wait( std.task.All( some ) ).Size( )
		catch( e as String )
			errors = errors + 1
		endtry
	next
	std.io.PrintLn( total as String + " " + errors as String )
	return 0
endfunction
