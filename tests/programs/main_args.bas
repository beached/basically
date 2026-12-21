' EXPECT: exit 1
' Main's arguments hold the program's name, and no others when there are none
FUNCTION Main( args AS String[] ) AS Int32
	RETURN args.Size( ) AS Int32
ENDFUNCTION
