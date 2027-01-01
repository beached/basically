' Reads twitter.json into classes and writes it back, timing both.  The file is
' one of the usual JSON benchmark files, and is not part of this repository
'
'   basically -O3 examples/json/twitter.bas -o twitter
'   ./twitter twitter.json
' The classes have the members that JSON Link's tests read; others are skipped
import std.json
import std.json_date
import benchmark
import std.time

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
	@std.json.date( "%a %b %d %H:%M:%S %z %Y" ) var created_at as std.time.SysSeconds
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
	@std.json.date( "%a %b %d %H:%M:%S %z %Y" ) var created_at as std.time.SysSeconds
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
	var file = std.io.MappedFile( args[1] )

	var bytes = file.size( )

	var result as Twitter
	benchmark.run( "twitter from_json", bytes, function( )
		result = std.json.from_json( Twitter, file )
	endfunction )

	var text = ""
	benchmark.run( "twitter to_json", bytes, function( )
		text = std.json.to_json( result )
	endfunction )

	var again = std.json.from_json( Twitter, text )
	std.io.println( "round trip: {}", std.json.to_json( again ) = text )
	return 0
endfunction
