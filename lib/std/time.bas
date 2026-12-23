' import std.time: lengths of time, a clock to measure them, and waiting

declare function __TimeNow lib "basically_runtime" alias "basically_time_now" ( ) as Int64
' Part of tasks, as other tasks can use the thread of one that sleeps
declare function __TokenSleep lib "basically_runtime" alias "basically_token_sleep" ( token as Handle, duration as Int64 )

' Whether every length of time in units of P, counted with an R, can be counted
' with a Rep in units of Period
function __LosesNothing( R as Type const, P as Type const, Rep as Type const, Period as Type const ) as Boolean
	if __is_float( Rep ) then
		return true
	endif
	return not __is_float( R ) and Period.Num / std.math.gcd( P.Num, Period.Num ) = 1 and P.Den / std.math.gcd( P.Den, Period.Den ) = 1
endfunction

' A length of time as a T, a BasicDuration
function __CastTime( of R, P )( time as std.time.BasicDuration( of R, P ), T as Type const ) as T
	const more = P.Num / std.math.gcd( P.Num, T.Period.Num ) * ( T.Period.Den / std.math.gcd( P.Den, T.Period.Den ) )
	const less = P.Den / std.math.gcd( P.Den, T.Period.Den ) * ( T.Period.Num / std.math.gcd( P.Num, T.Period.Num ) )
	if __is_float( R ) or __is_float( T.Rep ) then
		return T( ( ( time.count( ) as Float64 ) * ( more as Float64 ) / ( less as Float64 ) ) as T.Rep )
	endif
	if R is T.Rep and more = 1 and less = 1 then
		return T( time.count( ) as T.Rep )
	elseif std.refl.valid( std.refl.value( R ) + std.refl.value( T.Rep ) + std.refl.value( Int64 ) ) then
		alias Wide = std.refl.typeof( std.refl.value( R ) + std.refl.value( T.Rep ) + std.refl.value( Int64 ) )
		return T( ( ( time.count( ) as Wide ) * ( more as Wide ) / ( less as Wide ) ) as T.Rep )
	endif
	return T( ( ( time.count( ) as Int128 ) * ( more as Int128 ) / ( less as Int128 ) ) as T.Rep )
endfunction

' Nothing, in the largest unit that both are a whole number of
function __CommonTime( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) as std.time.BasicDuration( of std.refl.typeof( std.refl.value( R1 ) + std.refl.value( R2 ) ), std.Ratio( of std.math.gcd( P1.Num, P2.Num ), std.math.lcm( P1.Den, P2.Den ) ) ) where std.refl.valid( std.refl.value( R1 ) + std.refl.value( R2 ) )
	var result as std.time.BasicDuration( of std.refl.typeof( std.refl.value( R1 ) + std.refl.value( R2 ) ), std.Ratio( of std.math.gcd( P1.Num, P2.Num ), std.math.lcm( P1.Den, P2.Den ) ) )
	return result
endfunction

' A length of time counted so that it can be compared to one counted with a U:
' itself, or when one of them is floating point or unsigned and the other is
' not, with a type for both
function __LikeTime( of R, P )( time as std.time.BasicDuration( of R, P ), U as Type const ) as std.time.BasicDuration( of R, P ) where std.refl.valid( std.refl.value( R ) + std.refl.value( U ) )
	return time
endfunction

function __LikeTime( of R, P )( time as std.time.BasicDuration( of R, P ), U as Type const ) as std.time.BasicDuration( of Float64, P ) where not std.refl.valid( std.refl.value( R ) + std.refl.value( U ) ) and ( __is_float( R ) or __is_float( U ) )
	return std.time.BasicDuration( of Float64, P )( time.count( ) as Float64 )
endfunction

function __LikeTime( of R, P )( time as std.time.BasicDuration( of R, P ), U as Type const ) as std.time.BasicDuration( of Int128, P ) where not std.refl.valid( std.refl.value( R ) + std.refl.value( U ) ) and not __is_float( R ) and not __is_float( U )
	return std.time.BasicDuration( of Int128, P )( time.count( ) as Int128 )
endfunction

function __TimeUnit( num as Int64, den as Int64 ) as String
	if num = 1 then
		switch den
		case 1
			return "s"
		case 1000
			return "ms"
		case 1000000
			return "us"
		case 1000000000
			return "ns"
		endswitch
	elseif den = 1 then
		switch num
		case 60
			return "min"
		case 3600
			return "h"
		case 86400
			return "d"
		endswitch
		return std.format( "[{}]s", num )
	endif
	return std.format( "[{}/{}]s", num, den )
endfunction

function __TimeText( count as Int64 ) as String
	var size = count
	if size < 0 then
		size = -size
	endif
	if size >= 1000000000 or size < 0 then
		return __TimeDecimals( count, 1000000000 ) + "s"
	elseif size >= 1000000 then
		return __TimeDecimals( count, 1000000 ) + "ms"
	elseif size >= 1000 then
		return __TimeDecimals( count, 1000 ) + "us"
	endif
	return count as String + "ns"
endfunction

function __TimeDecimals( count as Int64, unit as Int64 ) as String
	var result = ( count / unit ) as String
	var rest = count % unit / ( unit / 1000 )
	if rest < 0 then
		rest = -rest
	endif
	if rest <> 0 then
		var digits = ( rest + 1000 ) as String
		var last = 3
		while rest % 10 = 0
			rest = rest / 10
			last = last - 1
		wend
		result.append( "." )
		for i = 1 to last + 1
			result.append( digits[i] )
		next
	endif
	return result
endfunction

namespace std.time
	' A length of time, which can be negative: a count, a Rep, of units that are
	' each Period seconds, a std.Ratio.  Converting with AS is only possible when
	' nothing is lost, and cast, floor, ceil and round do the rest
	class BasicDuration( of Rep, Period ) where Period.Num > 0
		private var units as Rep

		function BasicDuration( )
		endfunction

		function BasicDuration( count as Rep )
			units = count
		endfunction

		function BasicDuration( of R, P )( other as std.time.BasicDuration( of R, P ) ) where __LosesNothing( R, P, Rep, Period )
			units = __CastTime( other, std.time.BasicDuration( of Rep, Period ) ).count( )
		endfunction

		function count( ) as Rep
			return units
		endfunction

		' In another kind of duration, without the part of a unit that does not
		' fit, as for a conversion of a floating point number to an integer
		function cast( T as Type const ) as T
			return __CastTime( self, T )
		endfunction

		' The closest that is not more, not less, and either, with halves to the
		' even one
		function floor( T as Type const ) as T
			var result = __CastTime( self, T )
			if __LikeTime( result, Rep ) > __LikeTime( self, T.Rep ) then
				return result - T( 1 as T.Rep )
			endif
			return result
		endfunction

		function ceil( T as Type const ) as T
			var result = __CastTime( self, T )
			if __LikeTime( result, Rep ) < __LikeTime( self, T.Rep ) then
				return result + T( 1 as T.Rep )
			endif
			return result
		endfunction

		function round( T as Type const ) as T where __is_integer( T.Rep )
			var below = floor( T )
			var above = below + T( 1 as T.Rep )
			var to_below = __LikeTime( self, T.Rep ) - __LikeTime( below, Rep )
			var to_above = __LikeTime( above, Rep ) - __LikeTime( self, T.Rep )
			if to_below < to_above then
				return below
			elseif to_above < to_below or below.count( ) % ( 2 as T.Rep ) <> ( 0 as T.Rep ) then
				return above
			endif
			return below
		endfunction

		function abs( ) as std.time.BasicDuration( of Rep, Period )
			if units < ( 0 as Rep ) then
				return std.time.BasicDuration( of Rep, Period )( -units )
			endif
			return self
		endfunction

		function nanoseconds( ) as Int64
			return __CastTime( self, std.time.BasicDuration( of Int64, std.Nano ) ).count( )
		endfunction

		function seconds( ) as Float64
			return __CastTime( self, std.time.BasicDuration( of Float64, std.One ) ).count( )
		endfunction

		' The count and the unit, such as 90min.  A Duration is in the largest unit
		' that it has one of instead, with up to 3 decimals, which are not rounded,
		' such as 12.4ms
		operator as String
			if Rep is Int64 and Period is std.Nano then
				return __TimeText( units as Int64 )
			endif
			return units as String + __TimeUnit( Period.Num, Period.Den )
		endoperator
	endclass

	' The one to use when nothing asks for another: whole nanoseconds, up to about
	' 292 years
	alias Duration = std.time.BasicDuration( of Int64, std.Nano )
	alias Nanoseconds = std.time.BasicDuration( of Int64, std.Nano )
	alias Microseconds = std.time.BasicDuration( of Int64, std.Micro )
	alias Milliseconds = std.time.BasicDuration( of Int64, std.Milli )
	alias Seconds = std.time.BasicDuration( of Int64, std.One )
	alias Minutes = std.time.BasicDuration( of Int64, std.Ratio( of 60, 1 ) )
	alias Hours = std.time.BasicDuration( of Int64, std.Ratio( of 3600, 1 ) )
	alias Days = std.time.BasicDuration( of Int64, std.Ratio( of 86400, 1 ) )
	alias Weeks = std.time.BasicDuration( of Int64, std.Ratio( of 604800, 1 ) )

	' A time of a clock that never goes back, and that only means something
	' compared to another time of the same run of the program
	class Instant
		private var count = 0

		function Instant( )
		endfunction

		function Instant( nanoseconds as Int64 )
			count = nanoseconds
		endfunction

		function nanoseconds( ) as Int64
			return count
		endfunction
	endclass

	function seconds( count as Int64 ) as std.time.Duration
		return std.time.Duration( count * 1000000000 )
	endfunction

	function seconds( count as Float64 ) as std.time.Duration
		return std.time.Duration( ( count * 1000000000.0 ) as Int64 )
	endfunction

	function milliseconds( count as Int64 ) as std.time.Duration
		return std.time.Duration( count * 1000000 )
	endfunction

	function microseconds( count as Int64 ) as std.time.Duration
		return std.time.Duration( count * 1000 )
	endfunction

	unsafe function now( ) as std.time.Instant
		return std.time.Instant( __TimeNow( ) )
	endfunction

	' Does nothing for at least that long
	unsafe function sleep( of R, P )( time as std.time.BasicDuration( of R, P ) )
		__TokenSleep( __AddressHandle( 0 ), time.ceil( std.time.Duration ).count( ) )
	endfunction
endnamespace

' Of two lengths of time in different units, both are first counted in the
' largest unit that loses nothing
operator +( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 4 where std.refl.valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return Common( lhs.cast( Common ).count( ) + rhs.cast( Common ).count( ) )
endoperator

operator -( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 4 where std.refl.valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return Common( lhs.cast( Common ).count( ) - rhs.cast( Common ).count( ) )
endoperator

operator %( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 3 where std.refl.valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return Common( lhs.cast( Common ).count( ) % rhs.cast( Common ).count( ) )
endoperator

' How many times one fits in the other
operator /( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 3 where std.refl.valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return lhs.cast( Common ).count( ) / rhs.cast( Common ).count( )
endoperator

operator *( of R, P )( lhs as std.time.BasicDuration( of R, P ), rhs as R ) precedence 3 as std.time.BasicDuration( of R, P )
	return std.time.BasicDuration( of R, P )( lhs.count( ) * rhs )
endoperator

operator *( of R, P )( lhs as R, rhs as std.time.BasicDuration( of R, P ) ) precedence 3 as std.time.BasicDuration( of R, P )
	return std.time.BasicDuration( of R, P )( lhs * rhs.count( ) )
endoperator

operator /( of R, P )( lhs as std.time.BasicDuration( of R, P ), rhs as R ) precedence 3 as std.time.BasicDuration( of R, P )
	return std.time.BasicDuration( of R, P )( lhs.count( ) / rhs )
endoperator

operator -( of R, P )( time as std.time.BasicDuration( of R, P ) ) precedence 2 as std.time.BasicDuration( of R, P )
	return std.time.BasicDuration( of R, P )( -time.count( ) )
endoperator

operator =( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 10 as Boolean where std.refl.valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return lhs.cast( Common ).count( ) = rhs.cast( Common ).count( )
endoperator

operator <>( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 10 as Boolean where std.refl.valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return lhs.cast( Common ).count( ) <> rhs.cast( Common ).count( )
endoperator

operator <( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 10 as Boolean where std.refl.valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return lhs.cast( Common ).count( ) < rhs.cast( Common ).count( )
endoperator

operator <=( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 10 as Boolean where std.refl.valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return lhs.cast( Common ).count( ) <= rhs.cast( Common ).count( )
endoperator

operator >( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 10 as Boolean where std.refl.valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return lhs.cast( Common ).count( ) > rhs.cast( Common ).count( )
endoperator

operator >=( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 10 as Boolean where std.refl.valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return lhs.cast( Common ).count( ) >= rhs.cast( Common ).count( )
endoperator

' The time between two times
operator -( lhs as std.time.Instant, rhs as std.time.Instant ) precedence 4 as std.time.Duration
	return std.time.Duration( lhs.nanoseconds( ) - rhs.nanoseconds( ) )
endoperator

operator +( of R, P )( lhs as std.time.Instant, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.time.Instant
	return std.time.Instant( lhs.nanoseconds( ) + rhs.nanoseconds( ) )
endoperator

operator -( of R, P )( lhs as std.time.Instant, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.time.Instant
	return std.time.Instant( lhs.nanoseconds( ) - rhs.nanoseconds( ) )
endoperator

operator =( lhs as std.time.Instant, rhs as std.time.Instant ) precedence 10 as Boolean
	return lhs.nanoseconds( ) = rhs.nanoseconds( )
endoperator

operator <>( lhs as std.time.Instant, rhs as std.time.Instant ) precedence 10 as Boolean
	return lhs.nanoseconds( ) <> rhs.nanoseconds( )
endoperator

operator <( lhs as std.time.Instant, rhs as std.time.Instant ) precedence 10 as Boolean
	return lhs.nanoseconds( ) < rhs.nanoseconds( )
endoperator

operator <=( lhs as std.time.Instant, rhs as std.time.Instant ) precedence 10 as Boolean
	return lhs.nanoseconds( ) <= rhs.nanoseconds( )
endoperator

operator >( lhs as std.time.Instant, rhs as std.time.Instant ) precedence 10 as Boolean
	return lhs.nanoseconds( ) > rhs.nanoseconds( )
endoperator

operator >=( lhs as std.time.Instant, rhs as std.time.Instant ) precedence 10 as Boolean
	return lhs.nanoseconds( ) >= rhs.nanoseconds( )
endoperator
