' PROVIDES: std.binary.time
' Durations and time points in std.binary
import std.binary
import std.time

customize( of R, P ) std.Binary( of std.time.BasicDuration( of R, P ) )
	member units
endcustomize

customize( of C, D ) std.Binary( of std.time.BasicTimePoint( of C, D ) )
	member since
endcustomize
