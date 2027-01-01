' EXPECT: error has private members, so std.json needs it to opt in
import std.json

class Account
	var user = "ann"
	private var password = "secret"
endclass

function Main( ) as Int32
	std.io.println( std.json.to_json( Account( ) ) )
	return 0
endfunction
