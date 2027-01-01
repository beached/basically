' EXPECT: exit 0
' OUTPUT: {"id":"7","price":"2.50","totals":["1","-2"],"amount":"123456789012345678901234567890","maybe":"3"}
' OUTPUT: {"a":"5","b":[1,2]}
' OUTPUT: true
' Number options on member lines and functions of a block, and on std.BigInt
import std.bigint
import std.json
import std.json_bigint

class Order
	private var id = 0
	private var price = 0.0
	private var totals as Int64[]
	private var amount as std.BigInt
	private var maybe as Optional( of std.BigInt )

	function Order( )
	endfunction

	function Order( id as Int64, readonly price as Float64, readonly totals as Int64[], readonly amount as std.BigInt, readonly maybe as Optional( of std.BigInt ) )
		self.id = id
		self.price = price
		self.totals = totals
		self.amount = amount
		self.maybe = maybe
	endfunction

	function get_id( ) as Int64
		return id
	endfunction

	function get_price( ) as Float64
		return price
	endfunction

	function get_totals( ) as Int64[]
		return totals
	endfunction

	function get_amount( ) as std.BigInt
		return amount
	endfunction

	function get_maybe( ) as Optional( of std.BigInt )
		return maybe
	endfunction
endclass

customize std.json.Mapping( of Order )
	@std.json.quoted
	function id( readonly order as Order ) as Int64
		return order.get_id( )
	endfunction

	@std.json.quoted
	@std.json.ignored
	function skipped( readonly _ as Order ) as Int64
		return 0
	endfunction

	@std.json.quoted
	@std.json.decimal( 2 )
	function price( readonly order as Order ) as Float64
		return order.get_price( )
	endfunction

	@std.json.quoted
	function totals( readonly order as Order ) as Int64[]
		return order.get_totals( )
	endfunction

	@std.json.quoted
	function amount( readonly order as Order ) as std.BigInt
		return order.get_amount( )
	endfunction

	@std.json.quoted
	function maybe( readonly order as Order ) as Optional( of std.BigInt )
		return order.get_maybe( )
	endfunction
endcustomize

class Lines
	var a = 0
	var b as Int64[]
endclass

customize std.json.Mapping( of Lines )
	@std.json.quoted
	member a

	@std.json.number_or_quoted
	member b
endcustomize

function Main( ) as Int32
	var big = std.json.from_json( std.BigInt, "123456789012345678901234567890" )
	var three = std.json.from_json( Optional( of std.BigInt ), "3" )
	var order = Order( 7, 2.5, { 1, -2 }, big, three )
	std.io.println( std.json.to_json( order ) )

	var lines = std.json.from_json( Lines, "{\"a\":\"5\",\"b\":[1,\"2\"]}" )
	var written = std.json.to_json( lines )
	std.io.println( written )
	std.io.println( "{}", std.json.to_json( std.json.from_json( Lines, written ) ) = written )
	return 0
endfunction
