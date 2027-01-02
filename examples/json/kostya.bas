' The JSON test of https://github.com/kostya/benchmarks, as its
' json/test_dawjsonlink.cpp does it: the means of the x, y and z of the array
' "coordinates" in /tmp/1.json, read one element at a time with
' std.json.Elements.  notify and notify_with_pid are those of that repository's
' common/libnotify/libnotify.h, and tell its runner when the work starts and
' stops.  Build libnotify as a library, then:
'   basically -O3 -march=native -L <directory of libnotify.a> kostya.bas
import std.json

declare function notify lib "notify" ( msg as std.CString )
declare function notify_with_pid lib "notify" ( msg as std.CString )

class Coordinate
	var x = 0.0
	var y = 0.0
	var z = 0.0
endclass

' Sends "stop" when it is destroyed, however the work ends
class StopOnExit
	unsafe function ~StopOnExit( )
		notify( "stop" )
	endfunction
endclass

function calc( readonly text as Byte[] ) as Coordinate
	var mean = Coordinate( )
	var count = 0
	foreach c in std.json.Elements( of Coordinate )( text.view( 0, text.size( ) ), "coordinates" )
		count = count + 1
		mean.x = mean.x + c.x
		mean.y = mean.y + c.y
		mean.z = mean.z + c.z
	next
	mean.x = mean.x / count as Float64
	mean.y = mean.y / count as Float64
	mean.z = mean.z / count as Float64
	return mean
endfunction

function check( text as String )
	var bytes as Byte[]
	foreach byte in std.as_bytes( text )
		bytes.append( byte )
	next
	var got = calc( bytes )
	std.ensure( got.x = 2.0 and got.y = 0.5 and got.z = 0.25, $"Wrong means for {text}" )
endfunction

unsafe function run( readonly text as Byte[] ) as Coordinate
	notify_with_pid( "Basically (std.json.Elements)" )
	var stop = StopOnExit( )
	_ = stop
	return calc( text )
endfunction

function Main( )
	check( R"json({"coordinates":[{"x":2.0,"y":0.5,"z":0.25}]})json" )
	check( R"json({"coordinates":[{"y":0.5,"x":2.0,"z":0.25}]})json" )

	var text = std.io.read_bytes( "/tmp/1.json" )
	var result = run( text )
	std.io.println( $"coordinate_t {{x: {result.x}, y: {result.y}, z: {result.z}}}" )
endfunction
