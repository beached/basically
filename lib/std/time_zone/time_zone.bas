' import std.time_zone: the time of day in places, with the zones of the system's
' database.  The design is that of C++'s std::chrono
import std.time

' ----------------------------------------------------------------------------
' The system's compiled zone files (RFC 9636)
' ----------------------------------------------------------------------------
' Zones are read once, and kept until the program ends.  They never change after
' that, so threads can share them

function __ByteValue( byte as Byte ) as Int64
	return ( byte as UInt8 ) as Int64
endfunction

function __ByteChar( byte as Byte ) as Char8
	return ( byte as UInt8 ) as Char8
endfunction

' A directory of zone files, the zones that have been read, and all their names
declare function __ZoneDirectoryList intrinsic "global_slot" ( ) as Handle
declare function __ZoneList intrinsic "global_slot" ( ) as Handle
declare function __ZoneNameList intrinsic "global_slot" ( ) as Handle

class __LocalType
	' Seconds ahead of UTC
	var offset = 0
	var is_daylight = false
	var abbreviation = ""

	function Same( readonly other as __LocalType ) as Boolean
		return offset = other.offset and is_daylight = other.is_daylight and abbreviation = other.abbreviation
	endfunction
endclass

' What a zone does from first until just before last
class __ZoneSpan
	var first = -Int64.Max
	var last = Int64.Max
	var local as __LocalType
endclass

' Days since 1970 of a year's first day
function __DaysToYear( year as Int64 ) as Int64
	var y = year - 1
	return y * 365 + __FloorDivide( y, 4 ) - __FloorDivide( y, 100 ) + __FloorDivide( y, 400 ) - 719162
endfunction

function __IsLeapYear( year as Int64 ) as Boolean
	return year % 4 = 0 and ( year % 100 <> 0 or year % 400 = 0 )
endfunction

function __YearOf( time as Int64 ) as Int64
	var year = 1970 + time / 31556952
	while __DaysToYear( year ) * 86400 > time
		year = year - 1
	wend
	while __DaysToYear( year + 1 ) * 86400 <= time
		year = year + 1
	wend
	return year
endfunction

' A day of every year, and the local time then, that clocks change
class __YearlyChange
	' M: a weekday of a month, J: a day from 1 that never counts 29 February,
	' and N: a day from 0
	var kind = 78
	var month = 0
	var week = 0
	var day = 0
	var time = 7200

	' In seconds since 1970, of the local clock
	function in_year( year as Int64 ) as Int64
		var start = __DaysToYear( year )
		if kind = 78 then
			return ( start + day ) * 86400 + time
		endif
		if kind = 74 then
			var leap = 0
			if __IsLeapYear( year ) and day >= 60 then
				leap = 1
			endif
			return ( start + day - 1 + leap ) * 86400 + time
		endif
		var first = start + days_before( year, month - 1 )
		var next_month = start + days_before( year, month )
		' 1970-01-01 was a Thursday
		var weekday = ( ( first + 4 ) % 7 + 7 ) % 7
		var result = first + ( day - weekday + 7 ) % 7 + ( week - 1 ) * 7
		while result >= next_month
			result = result - 7
		wend
		return result * 86400 + time
	endfunction

	private function days_before( year as Int64, months as Int64 ) as Int64
		var before = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365 } as Int64[]
		if __IsLeapYear( year ) and months >= 2 then
			return before[months] + 1
		endif
		return before[months]
	endfunction
endclass

' What a zone does after the changes that its file lists
class __ZoneRule
	var standard as __LocalType
	var daylight as __LocalType
	var has_daylight = false
	var to_daylight as __YearlyChange
	var to_standard as __YearlyChange

	' The span of a time, not limited to when the rule starts
	function at( time as Int64 ) as __ZoneSpan
		var result = __ZoneSpan( )
		result.local = standard
		if not has_daylight then
			return result
		endif
		var year = __YearOf( time )
		' In order, except that changes at the same time are in any
		var times as Int64[]
		var is_daylight as Boolean[]
		for y = year - 1 to year + 2
			insert( times, is_daylight, to_daylight.in_year( y ) - standard.offset, true )
			insert( times, is_daylight, to_standard.in_year( y ) - daylight.offset, false )
		next
		' Daylight saving that ends when the next year's starts never does
		for n = 1 to times.size( )
			if times[n] = times[n - 1] then
				result.local = daylight
				return result
			endif
		next
		for n = 0 to times.size( )
			if times[n] > time then
				result.last = times[n]
				break
			endif
			result.first = times[n]
			if is_daylight[n] then
				result.local = daylight
			else
				result.local = standard
			endif
		next
		return result
	endfunction

	' After those at the same time or before
	private function insert( times as Int64[] mutable, is_daylight as Boolean[] mutable, time as Int64, daylight_starts as Boolean )
		var at = times.size( )
		while at > 0 and times[at - 1] > time
			at = at - 1
		wend
		times.insert( at, time )
		is_daylight.insert( at, daylight_starts )
	endfunction
endclass

' Reads a rule such as EST5EDT,M3.2.0,M11.1.0
class __RuleReader
	var text as Byte[]
	var at = 0

	' The next byte, or -1 past the last
	function peek( ) as Int64
		if at >= text.size( ) then
			return -1
		endif
		return __ByteValue( text[at] )
	endfunction

	function skip( wanted as Int64 ) as Boolean
		if peek( ) <> wanted then
			return false
		endif
		at = at + 1
		return true
	endfunction

	function number( result as Int64 mutable ) as Boolean
		var count = 0
		result = 0
		while count < 4 and peek( ) >= 48 and peek( ) <= 57
			result = result * 10 + ( peek( ) - 48 )
			at = at + 1
			count = count + 1
		wend
		return count > 0
	endfunction

	' Letters, or anything between < and >
	function name( result as String mutable ) as Boolean
		var quoted = skip( 60 )
		var units as Char8[]
		while peek( ) >= 0
			var c = peek( )
			if quoted then
				if c = 62 then
					break
				endif
			elseif not ( ( c >= 65 and c <= 90 ) or ( c >= 97 and c <= 122 ) ) then
				break
			endif
			units.append( __ByteChar( text[at] ) )
			at = at + 1
		wend
		if units.size( ) = 0 then
			return false
		endif
		if quoted then
			if not skip( 62 ) then
				return false
			endif
		endif
		result = __DecodeLossy( units )
		return true
	endfunction

	' hh, hh:mm or hh:mm:ss, with a sign or not
	function time( result as Int64 mutable ) as Boolean
		var negative = skip( 45 )
		if not negative then
			_ = skip( 43 )
		endif
		var n = 0
		if not number( n ) then
			return false
		endif
		result = n * 3600
		var units = { 60, 1 } as Int64[]
		foreach unit in units
			if not skip( 58 ) then
				break
			endif
			if not number( n ) then
				return false
			endif
			result = result + n * unit
		next
		if negative then
			result = -result
		endif
		return true
	endfunction

	function change( result as __YearlyChange mutable ) as Boolean
		if not skip( 44 ) then
			return false
		endif
		if skip( 77 ) then
			result.kind = 77
			if not number( result.month ) then
				return false
			endif
			if not skip( 46 ) then
				return false
			endif
			if not number( result.week ) then
				return false
			endif
			if not skip( 46 ) then
				return false
			endif
			if not number( result.day ) then
				return false
			endif
			if result.month < 1 or result.month > 12 or result.week < 1 or result.week > 5 or result.day > 6 then
				return false
			endif
		else
			result.kind = 78
			if skip( 74 ) then
				result.kind = 74
			endif
			if not number( result.day ) then
				return false
			endif
			if result.day > 365 or ( result.kind = 74 and result.day < 1 ) then
				return false
			endif
		endif
		if skip( 47 ) then
			return time( result.time )
		endif
		return true
	endfunction

	function read( result as __ZoneRule mutable ) as Boolean
		' These are how far behind UTC it is
		var behind = 0
		if not name( result.standard.abbreviation ) then
			return false
		endif
		if not time( behind ) then
			return false
		endif
		result.standard.offset = -behind
		if peek( ) < 0 then
			return true
		endif
		if not name( result.daylight.abbreviation ) then
			return false
		endif
		result.has_daylight = true
		result.daylight.is_daylight = true
		result.daylight.offset = result.standard.offset + 3600
		if peek( ) >= 0 and peek( ) <> 44 then
			if not time( behind ) then
				return false
			endif
			result.daylight.offset = -behind
		endif
		if not change( result.to_daylight ) then
			return false
		endif
		if not change( result.to_standard ) then
			return false
		endif
		return peek( ) < 0
	endfunction
endclass

class __Zone
	var name = ""
	' changes[n] is when types[of_change[n]] starts, in order.  Before the first
	' it is types[0]
	var types as __LocalType[]
	var changes as Int64[]
	var of_change as Int64[]
	var has_rule = false
	var rule as __ZoneRule

	function at( time as Int64 ) as __ZoneSpan
		' The first change after time
		var low = 0
		var high = changes.size( )
		while low < high
			var middle = ( low + high ) / 2
			if changes[middle] <= time then
				low = middle + 1
			else
				high = middle
			endif
		wend
		var result = __ZoneSpan( )
		if low = 0 then
			result.local = types[0]
		else
			result.local = types[of_change[low - 1]]
			result.first = changes[low - 1]
		endif
		if low < changes.size( ) then
			result.last = changes[low]
		elseif has_rule then
			var later = rule.at( time )
			result.last = later.last
			result.local = later.local
			if later.first > result.first then
				result.first = later.first
			endif
		endif
		return result
	endfunction
endclass

' Reads the big endian numbers of a zone file
class __ZoneFileReader
	var bytes as Byte[]
	var at = 0
	var ok = true

	' Passes over count bytes, and gives where they start
	function take( count as Int64 ) as Int64
		if count > bytes.size( ) - at then
			ok = false
			at = bytes.size( )
			return -1
		endif
		at = at + count
		return at - count
	endfunction

	' A number of size bytes, which has a sign when it is of 4 or 8
	function number( size as Int64 ) as Int64
		var start = take( size )
		if start < 0 then
			return 0
		endif
		var result = __ByteValue( bytes[start] )
		if size > 1 and result >= 128 then
			result = result - 256
		endif
		for n = 1 to size
			result = result * 256 + __ByteValue( bytes[start + n] )
		next
		return result
	endfunction
endclass

class __ZoneHeader
	var version = 0
	var utc_count = 0
	var standard_count = 0
	var leap_count = 0
	var change_count = 0
	var type_count = 0
	var name_size = 0

	function data_size( time_size as Int64 ) as Int64
		return change_count * ( time_size + 1 ) + type_count * 6 + name_size + leap_count * ( time_size + 4 ) + standard_count + utc_count
	endfunction

	function read( file as __ZoneFileReader mutable ) as Boolean
		var magic = file.take( 4 )
		' TZif
		if magic < 0 then
			return false
		endif
		if __ByteValue( file.bytes[magic] ) <> 84 or __ByteValue( file.bytes[magic + 1] ) <> 90 or __ByteValue( file.bytes[magic + 2] ) <> 105 or __ByteValue( file.bytes[magic + 3] ) <> 102 then
			return false
		endif
		var start = file.take( 16 )
		if start < 0 then
			return false
		endif
		version = __ByteValue( file.bytes[start] )
		var counts as Int64[]
		for n = 0 to 6
			var count = file.number( 4 )
			' No file is near this, and sizes cannot overflow
			if count < 0 or count > 1000000 then
				return false
			endif
			counts.append( count )
		next
		utc_count = counts[0]
		standard_count = counts[1]
		leap_count = counts[2]
		change_count = counts[3]
		type_count = counts[4]
		name_size = counts[5]
		return file.ok and type_count > 0 and type_count <= 256
	endfunction
endclass

' The zone that a file's bytes are of, and whether they are of one
function __ParseZone( readonly name as String, readonly bytes as Byte[], result as __Zone mutable ) as Boolean
	var file = __ZoneFileReader( )
	file.bytes = bytes
	var header = __ZoneHeader( )
	if not header.read( file ) then
		return false
	endif
	var time_size = 4
	if header.version <> 0 then
		' The same again follows, with 64 bit times
		_ = file.take( header.data_size( 4 ) )
		if not header.read( file ) then
			return false
		endif
		time_size = 8
	endif
	result.name = name
	var changes as Int64[]
	for n = 0 to header.change_count
		changes.append( file.number( time_size ) )
	next
	var of_change = file.take( header.change_count )
	var offsets as Int64[]
	var daylight as Boolean[]
	var name_starts as Int64[]
	for n = 0 to header.type_count
		offsets.append( file.number( 4 ) )
		daylight.append( file.number( 1 ) <> 0 )
		name_starts.append( file.number( 1 ) )
	next
	var names = file.take( header.name_size )
	_ = file.take( header.leap_count * ( time_size + 4 ) + header.standard_count + header.utc_count )
	if not file.ok then
		return false
	endif
	for n = 1 to changes.size( )
		if changes[n] < changes[n - 1] then
			return false
		endif
	next
	for n = 0 to offsets.size( )
		if name_starts[n] >= header.name_size or offsets[n] <= -93600 or offsets[n] >= 93600 then
			return false
		endif
		var units as Char8[]
		for i = name_starts[n] to header.name_size
			var unit = bytes[names + i]
			if __ByteValue( unit ) = 0 then
				break
			endif
			units.append( __ByteChar( unit ) )
		next
		var local = __LocalType( )
		local.offset = offsets[n]
		local.is_daylight = daylight[n]
		local.abbreviation = __DecodeLossy( units )
		result.types.append( local )
	next
	' Only the changes that change something
	var current = 0
	for n = 0 to changes.size( )
		var type = __ByteValue( bytes[of_change + n] )
		if type >= result.types.size( ) then
			return false
		endif
		if not result.types[type].Same( result.types[current] ) then
			result.changes.append( changes[n] )
			result.of_change.append( type )
			current = type
		endif
	next
	if time_size = 8 then
		' The footer is a rule between two new lines.  Without the first there is
		' none
		var start = file.at + 1
		if file.at >= bytes.size( ) or __ByteValue( bytes[file.at] ) <> 10 then
			start = bytes.size( )
		endif
		var reader = __RuleReader( )
		for n = start to bytes.size( )
			if __ByteValue( bytes[n] ) = 10 then
				break
			endif
			reader.text.append( bytes[n] )
		next
		if reader.text.size( ) > 0 then
			if not reader.read( result.rule ) then
				return false
			endif
			result.has_rule = true
		endif
	endif
	return true
endfunction

' The whole of a file, and whether it could be read, as a directory cannot
unsafe function __ReadZoneFile( readonly path as String, bytes as Byte[] mutable ) as Boolean
	try
		bytes = std.io.read_bytes( path )
		return true
	catch( e as std.fs.FileSystemError )
		_ = e
		return false
	endtry
endfunction

' The text of a file up to the first space or new line, or "" when there is none
unsafe function __ReadZoneWord( readonly path as String ) as String
	var bytes as Byte[]
	if not __ReadZoneFile( path, bytes ) then
		return ""
	endif
	var units as Char8[]
	foreach byte in bytes
		var c = __ByteValue( byte )
		if c = 32 or c = 9 or c = 13 or c = 10 then
			break
		endif
		units.append( __ByteChar( byte ) )
	next
	return __DecodeLossy( units )
endfunction

unsafe function __IsDirectory( readonly path as String ) as Boolean
	var dir = __OpenDirectory( path )
	if std.is_null( dir ) then
		return false
	endif
	_ = std.platform.posix.closedir( dir )
	return true
endfunction

unsafe function __OpenDirectory( readonly path as String ) as Handle
	when std.target.os = "macos" then
		return std.platform.macos.opendir( path )
	else
		return std.platform.linux.opendir( path )
	endwhen
endfunction

unsafe function __NextName( dir as Handle, name as String mutable ) as Boolean
	when std.target.os = "macos" then
		return std.platform.macos.next_name( dir, name )
	else
		return std.platform.linux.next_name( dir, name )
	endwhen
endfunction

class __ZoneDirectoryName
	var path = ""
endclass

' Where the zone files are, or "" when there are none.  TZDIR says so for the C
' library too
unsafe function __ZoneDirectory( ) as String
	var head = __ZoneDirectoryList( )
	var first = __ListFirst( head )
	if std.is_null( first ) then
		var directories = { "/usr/share/zoneinfo", "/usr/lib/zoneinfo", "/usr/share/lib/zoneinfo", "/etc/zoneinfo" }
		var chosen = ""
		if std.platform.posix.environment( "TZDIR", chosen ) then
			directories.insert( 0, chosen )
		endif
		var found = __ZoneDirectoryName( )
		foreach directory in directories
			if directory <> "" and __IsDirectory( directory ) then
				found.path = directory
				break
			endif
		next
		var node = __ListNode( found )
		if not __ListPush( head, node, first ) then
			__ListDiscard( __ZoneDirectoryName, node )
		endif
	endif
	var kept = __BorrowAt( __ZoneDirectoryName, __ListValue( __ListFirst( head ) ), 1 )
	return kept[0].path
endfunction

' Whether a name can only be of a file in the directory
function __IsZoneName( readonly name as String ) as Boolean
	var units = name.code_units( )
	if units.size( ) = 0 or units[0] = 47 as Char8 then
		return false
	endif
	var part_starts = true
	for n = 0 to units.size( )
		var c = units[n]
		if c = 0 as Char8 then
			return false
		endif
		if part_starts and ( c = 47 as Char8 or c = 46 as Char8 ) then
			return false
		endif
		part_starts = c = 47 as Char8
	next
	return true
endfunction

' The links in the database's source: for each, the zone and the other name for
' it.  Some systems have files only for the names in use today, and this has the
' old ones, such as US/Eastern, too
unsafe function __ZoneLinks( zones as String[] mutable, links as String[] mutable )
	var bytes as Byte[]
	if not __ReadZoneFile( __ZoneDirectory( ) + "/tzdata.zi", bytes ) then
		return
	endif
	var at = 0
	while at < bytes.size( )
		var stop = at
		while stop < bytes.size( ) and __ByteValue( bytes[stop] ) <> 10
			stop = stop + 1
		wend
		' L, a space, the zone, a space, and the link
		if stop - at >= 2 and __ByteValue( bytes[at] ) = 76 and __ByteValue( bytes[at + 1] ) = 32 then
			var zone as Char8[]
			var link as Char8[]
			var space = false
			for n = at + 2 to stop
				if not space and __ByteValue( bytes[n] ) = 32 then
					space = true
				elseif space then
					link.append( __ByteChar( bytes[n] ) )
				else
					zone.append( __ByteChar( bytes[n] ) )
				endif
			next
			if space then
				zones.append( __DecodeLossy( zone ) )
				links.append( __DecodeLossy( link ) )
			endif
		endif
		at = stop + 1
	wend
endfunction

' The zone of a name in the list that starts at node, or null
unsafe function __ListedZone( node as Handle, readonly name as String ) as Handle
	var at = node
	while not std.is_null( at )
		var zone = __BorrowAt( __Zone, __ListValue( at ), 1 )
		if zone[0].name = name then
			return __ListValue( at )
		endif
		at = __ListNext( at )
	wend
	return __AddressHandle( 0 )
endfunction

' Finds a zone, which lasts as long as the program, by its name.  Gives 0, 1
' when there is none of that name, or 2 when there is no database
unsafe function __FindZone( readonly name as String, zone as Handle mutable ) as Int32
	var directory = __ZoneDirectory( )
	if directory = "" then
		return 2 as Int32
	endif
	var head = __ZoneList( )
	var first = __ListFirst( head )
	var found = __ListedZone( first, name )
	if not std.is_null( found ) then
		zone = found
		return 0 as Int32
	endif
	if not __IsZoneName( name ) then
		return 1 as Int32
	endif
	var bytes as Byte[]
	if not __ReadZoneFile( directory + "/" + name, bytes ) then
		var zones as String[]
		var links as String[]
		__ZoneLinks( zones, links )
		var target = ""
		for n = 0 to links.size( )
			if links[n] = name and __IsZoneName( zones[n] ) then
				target = zones[n]
			endif
		next
		if target = "" then
			return 1 as Int32
		endif
		if not __ReadZoneFile( directory + "/" + target, bytes ) then
			return 1 as Int32
		endif
	endif
	var parsed = __Zone( )
	if not __ParseZone( name, bytes, parsed ) then
		return 1 as Int32
	endif
	var node = __ListNode( parsed )
	while not __ListPush( head, node, first )
		' Another thread may have read this one first
		found = __ListedZone( first, name )
		if not std.is_null( found ) then
			__ListDiscard( __Zone, node )
			zone = found
			return 0 as Int32
		endif
	wend
	zone = __ListValue( node )
	return 0 as Int32
endfunction

' The name of the zone that this computer, or TZ, is set to, or ""
unsafe function __CurrentZoneName( ) as String
	var set = ""
	if std.platform.posix.environment( "TZ", set ) then
		var units = set.code_units( )
		var start = 0
		if units.size( ) > 0 and units[0] = 58 as Char8 then
			start = 1
		endif
		var rest = __DecodeLossy( units.slice( start, units.size( ) - start ) )
		var after = __AfterZoneInfo( rest )
		if after <> "" then
			rest = after
		endif
		' An empty one means UTC to the C library
		if rest = "" then
			return "Etc/UTC"
		endif
		return rest
	endif
	var target = Char8[4096]
	var size = std.platform.posix.readlink( "/etc/localtime", target, 4096 as UInt64 )
	if size > 0 then
		var after = __AfterZoneInfo( __DecodeLossy( target.slice( 0, size ) ) )
		if after <> "" then
			return after
		endif
	endif
	return __ReadZoneWord( "/etc/timezone" )
endfunction

' What follows the first /zoneinfo/ of a path, or ""
function __AfterZoneInfo( readonly path as String ) as String
	var units = path.code_units( )
	var mark = "/zoneinfo/".code_units( )
	var n = 0
	while n + mark.size( ) <= units.size( )
		var same = true
		for i = 0 to mark.size( )
			if units[n + i] <> mark[i] then
				same = false
				break
			endif
		next
		if same then
			var start = n + mark.size( )
			return __DecodeLossy( units.slice( start, units.size( ) - start ) )
		endif
		n = n + 1
	wend
	return ""
endfunction

unsafe function __AddZoneNames( readonly directory as String, readonly prefix as String, names as String[] mutable )
	var path = directory + "/" + prefix
	var dir = __OpenDirectory( path )
	if std.is_null( dir ) then
		return
	endif
	var name = ""
	while __NextName( dir, name )
		' The same zones again, and names for the system's own
		var units = name.code_units( )
		if units[0] = 46 as Char8 or ( prefix = "" and ( name = "posix" or name = "right" or name = "posixrules" or name = "localtime" ) ) then
			continue
		endif
		if __IsDirectory( path + name ) then
			__AddZoneNames( directory, prefix + name + "/", names )
			continue
		endif
		var bytes as Byte[]
		if not __ReadZoneFile( path + name, bytes ) then
			continue
		endif
		if bytes.size( ) >= 4 and __ByteValue( bytes[0] ) = 84 and __ByteValue( bytes[1] ) = 90 and __ByteValue( bytes[2] ) = 105 and __ByteValue( bytes[3] ) = 102 then
			names.append( prefix + name )
		endif
	wend
	_ = std.platform.posix.closedir( dir )
endfunction

class __ZoneNames
	var names as String[]
endclass

' The names of all zones, in order, without repeats
unsafe function __AllZoneNames( ) as String[]
	var head = __ZoneNameList( )
	var first = __ListFirst( head )
	if std.is_null( first ) then
		var found as String[]
		var directory = __ZoneDirectory( )
		if directory <> "" then
			__AddZoneNames( directory, "", found )
			var zones as String[]
			var links as String[]
			__ZoneLinks( zones, links )
			foreach link in links
				found.append( link )
			next
		endif
		found.sort( )
		var result = __ZoneNames( )
		foreach name in found
			if result.names.size( ) = 0 or result.names[result.names.size( ) - 1] <> name then
				result.names.append( name )
			endif
		next
		var node = __ListNode( result )
		if not __ListPush( head, node, first ) then
			__ListDiscard( __ZoneNames, node )
		endif
	endif
	var kept = __BorrowAt( __ZoneNames, __ListValue( __ListFirst( head ) ), 1 )
	return kept[0].names
endfunction

' Which release of the database this is, or ""
unsafe function __ZoneDatabaseVersion( ) as String
	var directory = __ZoneDirectory( )
	' Where macOS has it
	var version = __ReadZoneWord( directory + "/+VERSION" )
	if version <> "" then
		return version
	endif
	' The first line is such as # version 2026c
	var bytes as Byte[]
	if not __ReadZoneFile( directory + "/tzdata.zi", bytes ) then
		return ""
	endif
	var start = "# version ".code_units( )
	if bytes.size( ) < start.size( ) then
		return ""
	endif
	for n = 0 to start.size( )
		if __ByteChar( bytes[n] ) <> start[n] then
			return ""
		endif
	next
	var units as Char8[]
	for n = start.size( ) to bytes.size( )
		if __ByteValue( bytes[n] ) = 10 then
			break
		endif
		units.append( __ByteChar( bytes[n] ) )
	next
	return __DecodeLossy( units )
endfunction

function __ZoneProblem( status as Int32, readonly name as String )
	if status = 1 as Int32 then
		throw std.ErrorType( "There is no time zone " + name )
	endif
	if status <> 0 as Int32 then
		throw std.ErrorType( "The system has no time zone database" )
	endif
endfunction

' ----------------------------------------------------------------------------
' RFC 9557: a date and time with its offset, and then the zone in brackets
' ----------------------------------------------------------------------------

' Whether text starts as RFC 3339 has a date and time, with an offset:
' 2024-02-29T13:14:15+01:00, or with decimals, or Z
function __IsRfc3339( readonly units ) as Boolean
	var shape_text = "0000-00-00T00:00:00"
	var shape = std.as_bytes( shape_text )
	if units.size( ) <= shape.size( ) then
		return false
	endif
	for n = 0 to shape.size( )
		var unit = __UnitOf( units, n )
		var expected = shape[n] as UInt8 as Int64
		if expected = 48 then
			if not __IsDigit( unit ) then
				return false
			endif
		elseif unit <> expected then
			return false
		endif
	next
	var at = shape.size( )
	if __UnitOf( units, at ) = 46 then
		at = at + 1
		if not __IsDigit( __UnitOf( units, at ) ) then
			return false
		endif
		while __IsDigit( __UnitOf( units, at ) )
			at = at + 1
		wend
	endif
	var sign = __UnitOf( units, at )
	if sign = 90 then
		return at + 1 = units.size( )
	endif
	if ( sign <> 43 and sign <> 45 ) or at + 6 <> units.size( ) then
		return false
	endif
	return __IsDigit( __UnitOf( units, at + 1 ) ) and __IsDigit( __UnitOf( units, at + 2 ) ) and __UnitOf( units, at + 3 ) = 58 and __IsDigit( __UnitOf( units, at + 4 ) ) and __IsDigit( __UnitOf( units, at + 5 ) )
endfunction

' A zone's name is parts with / between them.  . and .. are not parts, so a name
' cannot lead anywhere else in the zone files
function __IsZoneName( readonly units as View( of Byte[] ) ) as Boolean
	var length = 0
	var dots = 0
	for n = 0 to units.size( ) + 1
		var unit = 47
		if n < units.size( ) then
			unit = __UnitOf( units, n )
		endif
		if unit = 47 then
			if length = 0 or ( length = dots and length <= 2 ) then
				return false
			endif
			length = 0
			dots = 0
		else
			var letter = ( unit >= 65 and unit <= 90 ) or ( unit >= 97 and unit <= 122 )
			var first = letter or unit = 46 or unit = 95
			if not first and ( length = 0 or not ( __IsDigit( unit ) or unit = 45 or unit = 43 ) ) then
				return false
			endif
			if unit = 46 then
				dots = dots + 1
			endif
			length = length + 1
		endif
	next
	return true
endfunction

' A tag's key: lower case letters and _, and after the first, digits and - too
function __IsTagKey( readonly units as View( of Byte[] ) ) as Boolean
	for n = 0 to units.size( )
		var unit = __UnitOf( units, n )
		var first = ( unit >= 97 and unit <= 122 ) or unit = 95
		if not first and ( n = 0 or not ( __IsDigit( unit ) or unit = 45 ) ) then
			return false
		endif
	next
	return not units.is_empty( )
endfunction

' A tag's value: letters and digits, in parts with - between them
function __IsTagValue( readonly units as View( of Byte[] ) ) as Boolean
	var length = 0
	for n = 0 to units.size( )
		var unit = __UnitOf( units, n )
		if unit = 45 then
			if length = 0 then
				return false
			endif
			length = 0
		else
			var letter = ( unit >= 65 and unit <= 90 ) or ( unit >= 97 and unit <= 122 )
			if not letter and not __IsDigit( unit ) then
				return false
			endif
			length = length + 1
		endif
	next
	return length > 0
endfunction

' A String of bytes that have been checked to be ASCII
function __AsciiText( readonly bytes as View( of Byte[] ) ) as String
	var text = Byte[0]
	for n = 0 to bytes.size( )
		text.append( bytes[n] )
	next
	return String( text, std.optimization.promise_valid_data )
endfunction

' The zone that the suffix names, or "" when it is not one that can be used.
' Tags that are not understood are passed over, unless ! says that they cannot
' be.  u-ca, the calendar, is understood when it is this one
function __ReadSuffix( readonly units as View( of Byte[] ), at as Int64 ) as String
	var zone = ""
	var calendar = ""
	var calendar_critical = false
	var calendars_differ = false
	var is_first = true
	while at < units.size( )
		if __UnitOf( units, at ) <> 91 then
			return ""
		endif
		at = at + 1
		var critical = __UnitOf( units, at ) = 33
		if critical then
			at = at + 1
		endif
		var finish = at
		var equals = -1
		while finish < units.size( ) and __UnitOf( units, finish ) <> 93
			if equals < 0 and __UnitOf( units, finish ) = 61 then
				equals = finish
			endif
			finish = finish + 1
		wend
		if finish = units.size( ) then
			return ""
		endif
		if equals < 0 then
			' Only the first can be the zone
			var name = units.view( at, finish - at )
			if not is_first or not __IsZoneName( name ) then
				return ""
			endif
			zone = __AsciiText( name )
		else
			var key = units.view( at, equals - at )
			var value = units.view( equals + 1, finish - equals - 1 )
			' A key that starts with _ is for experiments, which this is not in
			if not __IsTagKey( key ) or not __IsTagValue( value ) or __UnitOf( key, 0 ) = 95 then
				return ""
			endif
			var text = __AsciiText( value )
			if __AsciiText( key ) = "u-ca" then
				if calendar = "" then
					calendar = text
				elseif calendar <> text then
					calendars_differ = true
				endif
				calendar_critical = calendar_critical or critical
				if critical and text <> "iso8601" and text <> "gregory" then
					return ""
				endif
			elseif critical then
				return ""
			endif
		endif
		is_first = false
		at = finish + 1
	wend
	if calendar_critical and calendars_differ then
		return ""
	endif
	return zone
endfunction

namespace std.time_zone
	' Which time to use for a local time that happens twice, as when clocks go
	' back
	enum Choose as UInt8
		earliest
		latest
	endenum

	' How often a local time happens in a zone
	enum LocalKind as UInt8
		once
		' It is skipped, as when clocks go forward
		never
		twice
	endenum

	' What a zone does from first until just before last
	class ZoneInfo
		var first as std.time.SysSeconds
		var last as std.time.SysSeconds
		' How far ahead of UTC it is
		var offset as std.time.Seconds
		var is_daylight = false
		' Such as EDT
		var abbreviation = ""
	endclass

	' What a zone does around a local time.  When it happens once both are the
	' same, and otherwise they are what comes before and after the change
	class LocalInfo
		var kind = std.time_zone.LocalKind.once
		var before as std.time_zone.ZoneInfo
		var after as std.time_zone.ZoneInfo
	endclass

	' A place's rules for the time, such as America/New_York.  Without a name it
	' is UTC, which needs no database.  The database keeps a zone until the
	' program ends and never changes it, so copies and tasks can share one
	class TimeZone unsafe sendable
		private var zone as Handle

		function TimeZone( )
		endfunction

		unsafe function TimeZone( readonly other as std.time_zone.TimeZone )
			zone = other.zone
		endfunction

		' Throws an ErrorType when there is none
		unsafe function TimeZone( readonly name as String )
			__ZoneProblem( __FindZone( name, zone ), name )
		endfunction

		unsafe function __SetCurrent( )
			_ = __ZoneDirectory( )
			__ZoneProblem( __FindZone( __CurrentZoneName( ), zone ), "for this system" )
		endfunction

		unsafe function name( ) as String
			if is_null( zone ) then
				return "Etc/UTC"
			endif
			var found = __BorrowAt( __Zone, zone, 1 )
			return found[0].name
		endfunction

		' What it does at a time
		unsafe function info( readonly time as std.time.SysSeconds ) as std.time_zone.ZoneInfo
			var result = std.time_zone.ZoneInfo( )
			if is_null( zone ) then
				result.abbreviation = "UTC"
				result.first = std.time.SysSeconds( std.time.Seconds( -Int64.Max ) )
				result.last = std.time.SysSeconds( std.time.Seconds( Int64.Max ) )
				return result
			endif
			' Years past this do not matter, and what is worked out cannot overflow
			var at = time.time_since_epoch( ).count( )
			if at > 36028797018963968 then
				at = 36028797018963968
			endif
			if at < -36028797018963968 then
				at = -36028797018963968
			endif
			var found = __BorrowAt( __Zone, zone, 1 )
			var span = found[0].at( at )
			result.first = std.time.SysSeconds( std.time.Seconds( span.first ) )
			result.last = std.time.SysSeconds( std.time.Seconds( span.last ) )
			result.offset = std.time.Seconds( span.local.offset )
			result.is_daylight = span.local.is_daylight
			result.abbreviation = span.local.abbreviation
			return result
		endfunction

		' What it does around a local time
		function local_info( of D )( readonly time as std.time.BasicTimePoint( of std.time.LocalClock, D ) ) as std.time_zone.LocalInfo
			return std.time_zone.local_info( self, time )
		endfunction

		' The local time at a time
		function to_local( of D )( readonly time as std.time.BasicTimePoint( of std.time.SystemClock, D ) ) as std.time.BasicTimePoint( of std.time.LocalClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
			return std.time_zone.to_local( self, time )
		endfunction

		' The time at a local time.  Without a Choose, one that happens twice or
		' never throws an ErrorType.  One that never does is the time of the change
		function to_sys( of D )( readonly time as std.time.BasicTimePoint( of std.time.LocalClock, D ) ) as std.time.BasicTimePoint( of std.time.SystemClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
			return std.time_zone.to_sys( self, time )
		endfunction

		function to_sys( of D )( readonly time as std.time.BasicTimePoint( of std.time.LocalClock, D ), choose as std.time_zone.Choose ) as std.time.BasicTimePoint( of std.time.SystemClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
			return std.time_zone.to_sys( self, time, choose )
		endfunction

		operator as String
			return name( )
		endoperator
	endclass

	' The zone of a name such as America/New_York.  Throws an ErrorType when there
	' is none
	function locate_zone( readonly name as String ) as std.time_zone.TimeZone
		return std.time_zone.TimeZone( name )
	endfunction

	' The zone that this computer is set to
	function current_zone( ) as std.time_zone.TimeZone
		var result = std.time_zone.TimeZone( )
		result.__SetCurrent( )
		return result
	endfunction

	' The names of all zones, in order
	unsafe function zone_names( ) as String[]
		return __AllZoneNames( )
	endfunction

	' Which release of the database this is, such as 2026c, or "" when that is not
	' known
	unsafe function database_version( ) as String
		return __ZoneDatabaseVersion( )
	endfunction

	' What follows works with any class that has a name( ) as String and an
	' info( std.time.SysSeconds ) as std.time_zone.ZoneInfo

	function local_info( of Zone, D )( zone as Zone, time as std.time.BasicTimePoint( of std.time.LocalClock, D ) ) as std.time_zone.LocalInfo
		var result = std.time_zone.LocalInfo( )
		var since = time.time_since_epoch( ).floor( std.time.Seconds )
		' No zone is a day from UTC, so this is before or at the right one
		var info = zone.info( std.time.SysSeconds( since - std.time.Hours( 26 ) ) )
		var found = false
		var before = info
		while true
			var there = std.time.SysSeconds( since - info.offset )
			if there >= info.first and there < info.last then
				if found then
					result.kind = std.time_zone.LocalKind.twice
					result.after = info
					return result
				endif
				found = true
				result.before = info
				result.after = info
			elseif there < info.first and not found then
				' It was past the end of the one before, and is not yet in this one
				result.kind = std.time_zone.LocalKind.never
				result.before = before
				result.after = info
				return result
			elseif there < info.first then
				return result
			endif
			if info.last > std.time.SysSeconds( since + std.time.Hours( 26 ) ) then
				return result
			endif
			before = info
			info = zone.info( info.last )
		wend
	endfunction

	function to_local( of Zone, D )( zone as Zone, time as std.time.BasicTimePoint( of std.time.SystemClock, D ) ) as std.time.BasicTimePoint( of std.time.LocalClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
		alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
		return std.time.BasicTimePoint( of std.time.LocalClock, Result )( time.time_since_epoch( ) + zone.info( time.floor( std.time.Seconds ) ).offset )
	endfunction

	function to_sys( of Zone, D )( zone as Zone, time as std.time.BasicTimePoint( of std.time.LocalClock, D ) ) as std.time.BasicTimePoint( of std.time.SystemClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
		alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
		var info = std.time_zone.local_info( zone, time )
		switch info.kind
		case std.time_zone.LocalKind.never
			throw ErrorType( time as String + " never happens in " + zone.name( ) + ": clocks go from " + info.before.abbreviation + " to " + info.after.abbreviation )
		case std.time_zone.LocalKind.twice
			throw ErrorType( time as String + " happens twice in " + zone.name( ) + ": in " + info.before.abbreviation + " and in " + info.after.abbreviation )
		case std.time_zone.LocalKind.once
			return std.time.BasicTimePoint( of std.time.SystemClock, Result )( time.time_since_epoch( ) - info.before.offset )
		endswitch
	endfunction

	function to_sys( of Zone, D )( readonly zone as Zone, time as std.time.BasicTimePoint( of std.time.LocalClock, D ), choose as std.time_zone.Choose ) as std.time.BasicTimePoint( of std.time.SystemClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
		alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
		var info = std.time_zone.local_info( zone, time )
		if info.kind = std.time_zone.LocalKind.never then
			return std.time.BasicTimePoint( of std.time.SystemClock, Result )( info.after.first )
		endif
		if choose = std.time_zone.Choose.latest then
			return std.time.BasicTimePoint( of std.time.SystemClock, Result )( time.time_since_epoch( ) - info.after.offset )
		endif
		return std.time.BasicTimePoint( of std.time.SystemClock, Result )( time.time_since_epoch( ) - info.before.offset )
	endfunction

	' A time in a zone.  It is kept as the time that it is everywhere, so what
	' the zone's clocks do does not change it.  D is a unit of a second or less
	class BasicZonedTime( of D, Zone ) where __LosesNothing( Int64, std.One, D.Rep, D.Period )
		private var place as Zone
		private var time as std.time.BasicTimePoint( of std.time.SystemClock, D )

		function BasicZonedTime( )
		endfunction

		function BasicZonedTime( readonly zone as Zone )
			place = zone
		endfunction

		function BasicZonedTime( readonly zone as Zone, readonly time as std.time.BasicTimePoint( of std.time.SystemClock, D ) )
			place = zone
			self.time = time
		endfunction

		function zone( ) as Zone
			return place
		endfunction

		function sys_time( ) as std.time.BasicTimePoint( of std.time.SystemClock, D )
			return time
		endfunction

		function local_time( ) as std.time.BasicTimePoint( of std.time.LocalClock, D )
			return std.time_zone.to_local( place, time )
		endfunction

		' What the zone does at this time
		function info( ) as std.time_zone.ZoneInfo
			return place.info( time.floor( std.time.Seconds ) )
		endfunction

		' The same time in another zone
		function to_zone( of Other )( readonly zone as Other ) as std.time_zone.BasicZonedTime( of D, Other )
			return std.time_zone.BasicZonedTime( of D, Other )( zone, time )
		endfunction

		operator as std.time.BasicTimePoint( of std.time.SystemClock, D )
			return time
		endoperator

		operator as std.time.BasicTimePoint( of std.time.LocalClock, D )
			return local_time( )
		endoperator

		' Such as 2017-07-05 23:07:09 EDT
		operator as String
			var info = info( )
			return std.time.BasicTimePoint( of std.time.LocalClock, D )( time.time_since_epoch( ) + info.offset ) as String + " " + info.abbreviation
		endoperator

		' As a pattern of % and letters says, such as %F %T %z
		function format( readonly pattern as String ) as String
			var info = info( )
			var fields = __TimeFields( )
			std.time.BasicTimePoint( of std.time.LocalClock, D )( time.time_since_epoch( ) + info.offset ).__Fill( fields )
			fields.offset = info.offset.count( )
			fields.zone = info.abbreviation
			return __FormatTime( fields, __letters, pattern )
		endfunction

		const __letters = "aAbBcCdDeFgGhHIjmMprRSTuUVwWxXyYzZ"
	endclass

	alias ZonedTime = std.time_zone.BasicZonedTime( of std.time.Duration, std.time_zone.TimeZone )
	alias ZonedSeconds = std.time_zone.BasicZonedTime( of std.time.Seconds, std.time_zone.TimeZone )

	' A time, or a local time, in a zone.  A local time that happens twice or
	' never needs a Choose, or throws an ErrorType
	function zoned_time( of Zone, D )( readonly zone as Zone, readonly time as std.time.BasicTimePoint( of std.time.SystemClock, D ) ) as std.time_zone.BasicZonedTime( of std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ), Zone )
		alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
		return std.time_zone.BasicZonedTime( of Result, Zone )( zone, std.time.BasicTimePoint( of std.time.SystemClock, Result )( time ) )
	endfunction

	function zoned_time( of Zone, D )( readonly zone as Zone, readonly time as std.time.BasicTimePoint( of std.time.LocalClock, D ) ) as std.time_zone.BasicZonedTime( of std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ), Zone )
		alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
		return std.time_zone.BasicZonedTime( of Result, Zone )( zone, std.time_zone.to_sys( zone, time ) )
	endfunction

	function zoned_time( of Zone, D )( readonly zone as Zone, readonly time as std.time.BasicTimePoint( of std.time.LocalClock, D ), choose as std.time_zone.Choose ) as std.time_zone.BasicZonedTime( of std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ), Zone )
		alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
		return std.time_zone.BasicZonedTime( of Result, Zone )( zone, std.time_zone.to_sys( zone, time, choose ) )
	endfunction

	' As RFC 9557 has it, such as 2024-02-29T13:14:15+01:00[Europe/Paris].
	' Offsets have no seconds there, which some old ones had.  The offset is then
	' the nearest minute, and the local time is the one that goes with it, so the
	' time is not changed.  Throws an ErrorType for a year before 0 or after 9999
	unsafe function format_rfc9557( of D, Zone )( readonly value as std.time_zone.BasicZonedTime( of D, Zone ) ) as String
		var offset = value.info( ).offset.count( )
		var minutes = ( std.math.abs( offset ) + 30 ) / 60
		var sign = "+"
		if offset < 0 and minutes <> 0 then
			sign = "-"
		endif
		var rounded = minutes * 60
		if sign = "-" then
			rounded = -rounded
		endif
		alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
		var local = std.time.BasicTimePoint( of std.time.LocalClock, Result )( value.sys_time( ).time_since_epoch( ) + std.time.Seconds( rounded ) )
		var text = local.format( "%FT%T" )
		var units = text.code_units( )
		if not __IsDigit( __UnitOf( units, 0 ) ) or __UnitOf( units, 4 ) <> 45 then
			throw std.ErrorType( "RFC 9557 has years from 0 to 9999 only" )
		endif
		return text + sign + __Digits( minutes / 60, 2 ) + ":" + __Digits( minutes % 60, 2 ) + "[" + value.zone( ).name( ) + "]"
	endfunction

	' Reads all of the text as RFC 9557 has it into value, which is only changed
	' when the result is ok( ).  The zone is the one in brackets, which there has
	' to be.  The offset has to be the one that the zone has at that time, to the
	' minute, or be Z or -00:00, which say the time in UTC and nothing of where it
	' was.  offset( ) and zone( ) of the result are what the text says
	unsafe function parse_rfc9557( of D )( readonly text as String, value as std.time_zone.BasicZonedTime( of D, std.time_zone.TimeZone ) mutable ) as std.time.ParseResult
		return std.time_zone.parse_rfc9557( std.as_bytes( text ), value )
	endfunction

	' The same of the bytes of the text
	unsafe function parse_rfc9557( of D )( readonly bytes as View( of Byte[] ), value as std.time_zone.BasicZonedTime( of D, std.time_zone.TimeZone ) mutable ) as std.time.ParseResult
		var suffix = 0
		while suffix < bytes.size( ) and ( bytes[suffix] as UInt8 ) <> 91u8
			suffix = suffix + 1
		wend
		var head = bytes.view( 0, suffix )
		if not __IsRfc3339( head ) then
			return std.time.ParseResult( )
		endif
		var name = __ReadSuffix( bytes, suffix )
		if name = "" then
			return std.time.ParseResult( )
		endif
		var time as std.time.BasicTimePoint( of std.time.SystemClock, D )
		var parsed = std.time.parse_iso8601( head, time )
		if not parsed.ok( ) then
			return std.time.ParseResult( )
		endif
		var zone as std.time_zone.TimeZone
		try
			zone = std.time_zone.locate_zone( name )
		catch( e as std.ErrorType )
			_ = e
			return std.time.ParseResult( )
		endtry
		var hlen = head.size( )
		var unknown_place = ( head[hlen - 1] as UInt8 ) = 90u8 or ( hlen >= 6 and ( head[hlen - 6] as UInt8 ) = 45u8 and ( head[hlen - 5] as UInt8 ) = 48u8 and ( head[hlen - 4] as UInt8 ) = 48u8 and ( head[hlen - 3] as UInt8 ) = 58u8 and ( head[hlen - 2] as UInt8 ) = 48u8 and ( head[hlen - 1] as UInt8 ) = 48u8 )
		if not unknown_place then
			var actual = zone.info( time.floor( std.time.Seconds ) ).offset.count( )
			if std.math.abs( actual - parsed.offset( ).count( ) * 60 ) >= 60 then
				return std.time.ParseResult( )
			endif
		endif
		value = std.time_zone.BasicZonedTime( of D, std.time_zone.TimeZone )( zone, time )
		return std.time.ParseResult( true, bytes.size( ), parsed.offset( ).count( ), name )
	endfunction
endnamespace

operator =( readonly lhs as std.time_zone.TimeZone, readonly rhs as std.time_zone.TimeZone ) precedence 10 as Boolean
	return lhs.name( ) = rhs.name( )
endoperator

operator <>( readonly lhs as std.time_zone.TimeZone, readonly rhs as std.time_zone.TimeZone ) precedence 10 as Boolean
	return not ( lhs = rhs )
endoperator

' The same time in the same zone
operator =( of D, E, Zone )( lhs as std.time_zone.BasicZonedTime( of D, Zone ), rhs as std.time_zone.BasicZonedTime( of E, Zone ) ) precedence 10 as Boolean
	return lhs.sys_time( ) = rhs.sys_time( ) and lhs.zone( ) = rhs.zone( )
endoperator

operator <>( of D, E, Zone )( readonly lhs as std.time_zone.BasicZonedTime( of D, Zone ), readonly rhs as std.time_zone.BasicZonedTime( of E, Zone ) ) precedence 10 as Boolean
	return not ( lhs = rhs )
endoperator
