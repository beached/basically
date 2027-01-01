' Reads twitter.json into classes and writes it back, timing both.  The file is
' one of the usual JSON benchmark files, and is not part of this repository
'
'   basically -O3 examples/json/twitter.bas -o twitter
'   ./twitter twitter.json
' The classes have the members that JSON Link's tests read; others are skipped
import std.json
import std.calendar
import benchmark
import std.time

' Twitter's dates are all one size, as in "Sun Aug 31 00:29:15 +0000 2014", so
' a mapping of our own can take each part from where it is.  std.json.date with
' the pattern "%a %b %d %H:%M:%S %z %Y" does the same, and checks more, but
' has to follow the pattern as it goes
class TwitterDate
	function write( of O, C )( out as O mutable, value as std.time.SysSeconds, _ as C )
		readonly var days = value.floor( std.time.Days )
		readonly var date = std.calendar.YearMonthDay( days )
		readonly var seconds = value.time_since_epoch( ).count( ) - days.time_since_epoch( ).count( ) * 86400
		readonly var year = date.year( ).number( )
		if year < 0 or year > 9999 then
			throw std.json.Error( "A year that is not 0 to 9999 cannot be written" )
		endif
		var text = "Sun Jan 00 00:00:00 +0000 0000"
		var units as Byte[const 30]
		var from = std.as_bytes( text )
		for n = 0 to 30
			units[n] = from[n]
		next
		copy_name( units, 0, "SunMonTueWedThuFriSat", std.calendar.Weekday( days ).number( ) )
		copy_name( units, 4, "JanFebMarAprMayJunJulAugSepOctNovDec", date.month( ).number( ) - 1 )
		put_two( units, 8, date.day( ).number( ) )
		put_two( units, 11, seconds / 3600 )
		put_two( units, 14, seconds / 60 % 60 )
		put_two( units, 17, seconds % 60 )
		put_two( units, 26, year / 100 )
		put_two( units, 28, year % 100 )
		var result = String( units, std.optimization.promise_valid_data )
		out.write_string( result )
	endfunction

	function parse( of R, C )( _ as Type const, reader as R mutable, _ as C ) as std.time.SysSeconds
		var start = reader.position( )
		var bad = false
		var result = reader.read_text( function( units )
			return read_date( units, bad )
		endfunction )
		if bad then
			reader.seek( start )
			throw reader.error( std.json.ParseReason.invalid_date, "Not a date as Twitter writes one" )
		endif
		return result
	endfunction

	' bad is set when units are not such a date
	function read_date( readonly units as View( of Byte[] ), bad as Boolean mutable ) as std.time.SysSeconds
		bad = units.size( ) <> 30
		var month = 0
		var day = 0
		var hour = 0
		var minute = 0
		var second = 0
		var offset = 0
		var year = 0
		if not bad then
			month = month_of( units )
			day = two( units, 8, bad )
			hour = two( units, 11, bad )
			minute = two( units, 14, bad )
			second = two( units, 17, bad )
			offset = two( units, 21, bad ) * 3600 + two( units, 23, bad ) * 60
			if ( units[20] as UInt8 ) = 45u8 then
				offset = -offset
			endif
			year = two( units, 26, bad ) * 100 + two( units, 28, bad )
		endif
		if bad or month = 0 or day < 1 or day > 31 or hour > 23 or minute > 59 or second > 59 then
			bad = true
			return std.time.SysSeconds( )
		endif
		readonly var date = std.calendar.YearMonthDay( std.calendar.Year( year ), std.calendar.Month( month ), std.calendar.Day( day ) )
		readonly var days = (date as std.time.SysDays).time_since_epoch( ).count( )
		return std.time.SysSeconds( std.time.Seconds( days * 86400 + hour * 3600 + minute * 60 + second - offset ) )
	endfunction

	' The number in the two bytes at at.  bad is set when they are not digits
	private function two( readonly units as View( of Byte[] ), at as Int64, bad as Boolean mutable ) as Int64
		readonly var tens = ( units[at] as UInt8 ) as Int64 - 48
		readonly var ones = ( units[at + 1] as UInt8 ) as Int64 - 48
		if tens < 0 or tens > 9 or ones < 0 or ones > 9 then
			bad = true
		endif
		return tens * 10 + ones
	endfunction

	' The month named at 4, from 1, or 0
	private function month_of( readonly units as View( of Byte[] ) ) as Int64
		switch ( units[4] as UInt8 ) as Int64 * 65536 + ( units[5] as UInt8 ) as Int64 * 256 + ( units[6] as UInt8 ) as Int64
		case &H4A616E
			return 1
		case &H466562
			return 2
		case &H4D6172
			return 3
		case &H417072
			return 4
		case &H4D6179
			return 5
		case &H4A756E
			return 6
		case &H4A756C
			return 7
		case &H417567
			return 8
		case &H536570
			return 9
		case &H4F6374
			return 10
		case &H4E6F76
			return 11
		case &H446563
			return 12
		default
			return 0
		endswitch
	endfunction

	private function put_two( units as Byte[const 30] mutable, at as Int64, value as Int64 )
		units[at] = UInt8.from_wrapped( 48 + value / 10 ) as Byte
		units[at + 1] = UInt8.from_wrapped( 48 + value % 10 ) as Byte
	endfunction

	' Copies the three letters of name number index of names
	private function copy_name( units as Byte[const 30] mutable, at as Int64, readonly names as String, index as Int64 )
		var from = std.as_bytes( names )
		for n = 0 to 3
			units[at + n] = from[index * 3 + n]
		next
	endfunction
endclass

const twitter_date = TwitterDate( )

class Metadata
	var result_type = ""
	var iso_language_code = ""
endclass

class UrlsElement
	var url = ""
	var expanded_url = ""
	var display_url = ""
	var indices as Int32[]
endclass

class Url
	var urls as UrlsElement[]
endclass

class Entities
	var url as Optional( of Url )
	var description as Optional( of Url )
endclass

class User
	var id = 0
	var id_str = ""
	var name = ""
	var screen_name = ""
	var location = ""
	var description = ""
	var url as Optional( of String )
	var entities as Entities
	@std.json.name( "protected" ) var is_protected = false
	var followers_count = 0i32
	var friends_count = 0i32
	var listed_count = 0i32
	@twitter_date var created_at as std.time.SysSeconds
	var favourites_count = 0i32
	var geo_enabled = false
	var verified = false
	var statuses_count = 0i32
	var lang = ""
	var contributors_enabled = false
	var is_translator = false
	var is_translation_enabled = false
	var profile_background_color = ""
	var profile_background_image_url = ""
	var profile_background_image_url_https = ""
	var profile_background_tile = false
	var profile_image_url = ""
	var profile_image_url_https = ""
	var profile_banner_url as Optional( of String )
	var profile_link_color = ""
	var profile_sidebar_border_color = ""
	var profile_sidebar_fill_color = ""
	var profile_text_color = ""
	var profile_use_background_image = false
	var default_profile = false
	var default_profile_image = false
	var following = false
	var follow_request_sent = false
	var notifications = false
endclass

class Tweet
	var metadata as Metadata
	@twitter_date var created_at as std.time.SysSeconds
	var id = 0
	var id_str = ""
	var text = ""
	var source = ""
	var truncated = false
	var in_reply_to_status_id as Optional( of Int64 )
	var in_reply_to_status_id_str as Optional( of String )
	var in_reply_to_user_id as Optional( of Int64 )
	var in_reply_to_user_id_str as Optional( of String )
	var in_reply_to_screen_name as Optional( of String )
	var user as User
	var retweet_count = 0i32
	var favorite_count as Optional( of Int32 )
	var entities as Entities
	var favorited = false
	var retweeted = false
	var possibly_sensitive as Optional( of Boolean )
	var lang = ""
endclass

class SearchMetadata
	var completed_in = 0.0
	var max_id = 0
	var max_id_str = ""
	var next_results = ""
	var query = ""
	var refresh_url = ""
	var count = 0
	var since_id = 0
	var since_id_str = ""
endclass

class Twitter
	var statuses as Tweet[]
	var search_metadata as SearchMetadata
endclass

function Main( args as String[] ) as Int32
	if args.size( ) <> 2 then
		std.io.println( "usage: {} twitter.json", args[0] )
		return 1
	endif
	readonly var file = std.io.MappedFile( args[1] )

	readonly var bytes = file.size( )

	var result as Twitter
	benchmark.run( "twitter from_json", bytes, function( )
		result = std.json.from_json( Twitter, file )
	endfunction )

	var text = ""
	benchmark.run( "twitter to_json", bytes, function( )
		text = std.json.to_json( result )
	endfunction )

	readonly var again = std.json.from_json( Twitter, text )
	std.io.println( "round trip: {}", std.json.to_json( again ) = text )
	return 0
endfunction
