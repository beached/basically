' EXPECT: exit 0
' OUTPUT: Ann 42 true
' OUTPUT: Bo 7 false
' OUTPUT: Cy 1 false
' OUTPUT: 2 3 4 x none
' OUTPUT: 1 2 3
' OUTPUT: 5
' OUTPUT: {"name":"Di","age":9,"member":true}
' Objects are read into classes whose members are all public, with the keys in
' any order
import std.json

class Person
	var name as String
	var age as Int32
	@std.json.name( "member" ) var is_member as Boolean
endclass

class Item
	var id as Int64
endclass

class Order
	var items as Item[]
	var note as Optional( of String )
	var buyer as Person
endclass

class Tree
	var id = 0
	var children as Tree[]
endclass

class Empty
endclass

function show( readonly p as Person )
	std.io.println( "{} {} {}", p.name, p.age, p.is_member )
endfunction

function Main( ) as Int32
	show( std.json.from_json( Person, "{\"name\":\"Ann\",\"age\":42,\"member\":true}" ) )
	show( std.json.from_json( Person, " { \"member\" : false , \"age\" : 7 , \"name\" : \"Bo\" } " ) )
	' Unknown keys are passed over, and a key can be spelled with escapes
	show( std.json.from_json( Person, "{\"x\":[1,{\"y\":[]},\"\\n\",-2.5e3,null,{}],\"n\\u0061me\":\"Cy\",\"member\":false,\"age\":1,\"z\":{\"a\":true}}" ) )

	var order = std.json.from_json( Order, "{\"buyer\":{\"age\":3,\"name\":\"x\",\"member\":true},\"items\":[{\"id\":2},{\"id\":4}]}" )
	var note = "none"
	if order.note.has_value( ) then
		note = order.note.value( )
	endif
	std.io.println( "{} {} {} {} {}", order.items[0].id, order.buyer.age, order.items[1].id, order.buyer.name, note )

	var tree = std.json.from_json( Tree, "{\"id\":1,\"children\":[{\"children\":[{\"id\":3,\"children\":[]}],\"id\":2}]}" )
	std.io.println( "{} {} {}", tree.id, tree.children[0].id, tree.children[0].children[0].id )

	var all = std.json.from_json( Empty[], "[{},{\"a\":1},{},{},{}]" )
	std.io.println( all.size( ) )

	std.io.println( std.json.to_json( std.json.from_json( Person, "{\"member\":true,\"age\":9,\"name\":\"Di\"}" ) ) )
	return 0
endfunction
