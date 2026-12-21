' EXPECT: exit 0
' Creating arrays, literals, and reading and writing elements
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = Int32[3]
	IF a.Size( ) <> 3 OR a[0] <> 0 OR a[2] <> 0 THEN
		RETURN 1
	ENDIF
	a[1] = 5
	a[2] = a[1] + 1
	IF a[1] <> 5 OR a[2] <> 6 THEN
		RETURN 2
	ENDIF
	VAR b = Int32[4]( 7 )
	IF b.Size( ) <> 4 OR b[0] <> 7 OR b[3] <> 7 THEN
		RETURN 3
	ENDIF
	VAR c = Int64[0]
	VAR d AS Float64[]
	IF NOT c.IsEmpty( ) OR NOT d.IsEmpty( ) OR c.Rank( ) <> 1 THEN
		RETURN 4
	ENDIF
	VAR e = {1, 2, 3, 4}
	IF NOT( e IS Int64[] ) OR e.Size( ) <> 4 OR e[3] <> 4 THEN
		RETURN 5
	ENDIF
	VAR f = {1, 2} AS Int32[]
	IF NOT( f IS Int32[] ) OR f[1] <> 2 THEN
		RETURN 6
	ENDIF
	' Elements are widened to the literal's type
	VAR small = Int8( 3 )
	VAR g = {small, 4} AS Int32[]
	IF g[0] <> 3 OR g[1] <> 4 THEN
		RETURN 7
	ENDIF
	VAR h = {1.5, 2.5}
	IF NOT( h IS Float64[] ) OR h[1] <> 2.5 THEN
		RETURN 8
	ENDIF
	VAR flags = Boolean[2]( TRUE )
	IF NOT flags[1] OR flags.Size( 0 ) <> 2 THEN
		RETURN 9
	ENDIF
	VAR n = 3
	VAR sized = Int64[n * 2]
	IF sized.Size( ) <> 6 THEN
		RETURN 10
	ENDIF
	RETURN 0
ENDFUNCTION
