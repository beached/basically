' EXPECT: exit 0
' OUTPUT: sum 4950
' OUTPUT: words ab
' OUTPUT: done
' std.optimization.prefetch is only a hint: it reads and changes nothing, and
' an index that the values do not have does no harm
function Main( )
	var values as Int64[]
	for i = 0 to 100
		values.append( i )
	next
	var sum = 0
	for i = 0 to values.size( )
		std.optimization.prefetch( values.view( 0, values.size( ) ), i + 16 )
		sum = sum + values[i]
	next
	std.io.println( "sum {}", sum )

	' Of elements that are not plain numbers
	var words as String[]
	words.append( "a" )
	words.append( "b" )
	std.optimization.prefetch( words.view( 0, words.size( ) ), 1 )
	std.io.println( "words {}{}", words[0], words[1] )

	var none as Byte[]
	std.optimization.prefetch( none.view( 0, 0 ), 0 )
	std.optimization.prefetch( values.view( 0, values.size( ) ), -1 )
	std.optimization.prefetch( values.view( 0, values.size( ) ), 100 )
	std.optimization.prefetch( values.view( 0, values.size( ) ), Int64.Max )
	std.optimization.prefetch( values.view( 0, values.size( ) ), Int64.Min )
	std.io.println( "done" )
endfunction
