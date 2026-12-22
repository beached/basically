' The Mandelbrot set, as in the Computer Language Benchmarks Game, using
' every thread:
' https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/mandelbrot.html
'
'   basically -O3 examples/mandelbrot_tasks.bas -o mandelbrot_tasks
'   ./mandelbrot_tasks 16000 > mandelbrot.pbm
'
' Writes an N by N bitmap of [-1.5-i, 0.5+i] to standard output, one bit for
' each pixel.  A vector has a lane for each of the 8 pixels in a byte, and tasks
' work out the rows.  mandelbrot.bas does the same with one thread
alias simd = std.simd

const iterations = 50
' Pixels are only tested for having all escaped once in this many iterations
const batch = 5

' The 8 pixels at cr + ci * i, the first in the highest bit.  Pixels that
' escape never come back, so testing them at the end is enough
function Pixels( cr as simd.Float64x8, ci as Float64 ) as Byte
	var zr as simd.Float64x8
	var zi as simd.Float64x8
	var rr as simd.Float64x8
	var ii as simd.Float64x8
	for n = 0 to iterations / batch
		for m = 0 to batch
			zi = ( zr + zr ) * zi + ci
			zr = rr - ii + cr
			rr = zr * zr
			ii = zi * zi
		next
		if not simd.any( rr + ii <= 4.0 ) then
			return 0 as UInt8 as Byte
		endif
	next
	var bits = simd.Int64x8( 128, 64, 32, 16, 8, 4, 2, 1 )
	return simd.sum( simd.select( rr + ii <= 4.0, bits, simd.Int64x8( 0 ) ) ) as UInt8 as Byte
endfunction

function Row( y as Int64, size as Int64 ) as Byte[]
	var row = Byte[( size + 7 ) / 8]
	var scale = 2.0 / size as Float64
	var ci = y as Float64 * scale - 1.0
	var lanes = simd.Float64x8( 0.0, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0 )
	for n = 0 to row.size( )
		row[n] = Pixels( ( lanes + ( n * 8 ) as Float64 ) * scale - 1.5, ci )
	next
	return row
endfunction

function Main( args as String[] ) as Int32
	var size = 200
	if args.size( ) > 1 then
		var parsed = std.numeric.from_chars( args[1], size )
		if not parsed.ok( ) or parsed.count <> args[1].size( ) then
			size = 0
		endif
	endif
	if size < 1 then
		std.io.println( "usage: mandelbrot_tasks size" )
		return 1
	endif

	var ys as Int64[]
	for y = 0 to size
		ys.append( y )
	next
	var rows = std.task.parallel_map( ys, function( y ) Row( y, size ) )

	' Need to write binary to stdout, not Unicode
	var out = std.io.open_write( "/dev/stdout" )
	out.println( "P4\n{} {}", size, size )
	foreach row in rows
		out.write_bytes( row )
	next
	out.close( )
	return 0
endfunction
