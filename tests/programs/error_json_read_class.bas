' EXPECT: error std.json cannot read Account, which has private members or a constructor, without a construct
import std.json

class Account
	var user = "ann"
	private var password = "secret"
endclass

function Main( ) as Int32
	_ = std.json.from_json( Account, "{}" )
	return 0
endfunction
