' EXPECT: error std.json cannot read Temperature, which has private members or a constructor, without a construct
import std.json

class Temperature
	var degrees = 0.0

	function Temperature( kelvin as Float64 )
		degrees = kelvin - 273.15
	endfunction
endclass

function Main( ) as Int32
	_ = std.json.from_json( Temperature, "{}" )
	return 0
endfunction
