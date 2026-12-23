// The time zones of std.time_zone.  In a file of its own so that only programs
// that use them are linked with it.
//
// On Windows they are std::chrono's, which has them from the system.  Elsewhere
// they are read from the system's compiled zone files (RFC 9636).  libstdc++
// works them out from the database's source instead, and versions 15 and 16 get
// some changes wrong

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

#if defined( _WIN32 ) and not defined( BASICALLY_ZONES_FROM_CHRONO )
#define BASICALLY_ZONES_FROM_CHRONO
#endif

#if defined( BASICALLY_ZONES_FROM_CHRONO )
#include <chrono>
#else
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#endif

#define BASICALLY_EXPORT extern "C" __attribute__( ( visibility( "default" ) ) )

namespace {
	// What finding a zone gives
	constexpr std::int32_t found = 0;
	constexpr std::int32_t not_found = 1;
	constexpr std::int32_t no_database = 2;

	// Copies as much of text as there is room for, and gives its whole size
	std::int64_t copy_text( std::string_view text, char *units,
	                        std::int64_t capacity ) {
		auto const count =
		  std::min( static_cast<std::int64_t>( text.size( ) ), capacity );
		if( count > 0 ) {
			std::memcpy( units, text.data( ), static_cast<std::size_t>( count ) );
		}
		return static_cast<std::int64_t>( text.size( ) );
	}

#if not defined( BASICALLY_ZONES_FROM_CHRONO )
	constexpr std::int64_t seconds_per_day = 86400;
	constexpr std::int64_t no_time = std::numeric_limits<std::int64_t>::max( );

	struct LocalType {
		std::int64_t offset = 0;
		bool is_daylight = false;
		std::string abbreviation{ };

		bool operator==( LocalType const & ) const = default;
	};

	struct Span {
		std::int64_t first = -no_time;
		std::int64_t last = no_time;
		LocalType const *type = nullptr;
	};

	// Days since 1970 of a year's first day
	constexpr std::int64_t days_to_year( std::int64_t year ) {
		auto const y = year - 1;
		auto const floor_div = []( std::int64_t n, std::int64_t d ) {
			return n / d - ( n % d < 0 ? 1 : 0 );
		};
		return y * 365 + floor_div( y, 4 ) - floor_div( y, 100 ) +
		       floor_div( y, 400 ) - 719162;
	}

	constexpr bool is_leap( std::int64_t year ) {
		return year % 4 == 0 and ( year % 100 != 0 or year % 400 == 0 );
	}

	constexpr std::int64_t year_of( std::int64_t time ) {
		auto year = 1970 + time / 31556952;
		while( days_to_year( year ) * seconds_per_day > time ) {
			--year;
		}
		while( days_to_year( year + 1 ) * seconds_per_day <= time ) {
			++year;
		}
		return year;
	}

	// A day of every year, and the local time then, that clocks change
	struct YearlyChange {
		// M: a weekday of a month, J: a day from 1 that never counts 29 February,
		// and N: a day from 0
		char kind = 'N';
		std::int64_t month = 0;
		std::int64_t week = 0;
		std::int64_t day = 0;
		std::int64_t time = 7200;

		// In seconds since 1970, of the local clock
		[[nodiscard]] std::int64_t in_year( std::int64_t year ) const {
			auto const start = days_to_year( year );
			if( kind == 'N' ) {
				return ( start + day ) * seconds_per_day + time;
			}
			if( kind == 'J' ) {
				auto const leap = is_leap( year ) and day >= 60 ? 1 : 0;
				return ( start + day - 1 + leap ) * seconds_per_day + time;
			}
			constexpr std::int64_t before[] = {
			  0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365 };
			auto const day_before = [&]( std::int64_t m ) {
				return start + before[m] + ( is_leap( year ) and m >= 2 ? 1 : 0 );
			};
			auto const first = day_before( month - 1 );
			// 1970-01-01 was a Thursday
			auto const weekday = ( ( first + 4 ) % 7 + 7 ) % 7;
			auto result = first + ( day - weekday + 7 ) % 7 + ( week - 1 ) * 7;
			while( result >= day_before( month ) ) {
				result -= 7;
			}
			return result * seconds_per_day + time;
		}
	};

	// What a zone does after the changes that its file lists
	struct Rule {
		LocalType standard{ };
		std::optional<LocalType> daylight{ };
		YearlyChange to_daylight{ };
		YearlyChange to_standard{ };

		// The span of a time, not limited to when the rule starts
		[[nodiscard]] Span at( std::int64_t time ) const {
			auto result = Span{ };
			result.type = &standard;
			if( not daylight ) {
				return result;
			}
			auto const year = year_of( time );
			// In order, except that changes at the same time are in any
			struct Change {
				std::int64_t time;
				LocalType const *type;
			};
			auto changes = std::vector<Change>{ };
			for( auto y = year - 1; y <= year + 1; ++y ) {
				changes.push_back(
				  { to_daylight.in_year( y ) - standard.offset, &*daylight } );
				changes.push_back(
				  { to_standard.in_year( y ) - daylight->offset, &standard } );
			}
			std::stable_sort( changes.begin( ),
			                  changes.end( ),
			                  []( Change const &l, Change const &r ) {
				                  return l.time < r.time;
			                  } );
			// Daylight saving that ends when the next year's starts never does
			auto const is_always = [&] {
				for( std::size_t n = 1; n < changes.size( ); ++n ) {
					if( changes[n].time == changes[n - 1].time ) {
						return true;
					}
				}
				return false;
			}( );
			if( is_always ) {
				result.type = &*daylight;
				return result;
			}
			for( auto const &c : changes ) {
				if( c.time > time ) {
					result.last = c.time;
					break;
				}
				result.first = c.time;
				result.type = c.type;
			}
			return result;
		}
	};

	// Reads a rule such as EST5EDT,M3.2.0,M11.1.0
	class RuleReader {
		std::string_view text;

		bool skip( char c ) {
			if( text.empty( ) or text.front( ) != c ) {
				return false;
			}
			text.remove_prefix( 1 );
			return true;
		}

		static bool is_digit( char c ) {
			return c >= '0' and c <= '9';
		}

		std::optional<std::int64_t> number( ) {
			auto result = std::int64_t{ 0 };
			auto count = std::size_t{ 0 };
			while( count < text.size( ) and count < 4 and is_digit( text[count] ) ) {
				result = result * 10 + ( text[count] - '0' );
				++count;
			}
			text.remove_prefix( count );
			return count > 0 ? std::optional( result ) : std::nullopt;
		}

		std::optional<std::string> name( ) {
			auto const quoted = skip( '<' );
			auto count = std::size_t{ 0 };
			while( count < text.size( ) and
			       ( quoted ? text[count] != '>'
			                : ( text[count] >= 'A' and text[count] <= 'Z' ) or
			                    ( text[count] >= 'a' and text[count] <= 'z' ) ) ) {
				++count;
			}
			auto result = std::string( text.substr( 0, count ) );
			text.remove_prefix( count );
			if( result.empty( ) or ( quoted and not skip( '>' ) ) ) {
				return std::nullopt;
			}
			return result;
		}

		// hh, hh:mm or hh:mm:ss, with a sign or not
		std::optional<std::int64_t> time( ) {
			auto const negative = skip( '-' );
			if( not negative ) {
				(void)skip( '+' );
			}
			auto const hours = number( );
			if( not hours ) {
				return std::nullopt;
			}
			auto result = *hours * 3600;
			for( auto const unit : { 60, 1 } ) {
				if( not skip( ':' ) ) {
					break;
				}
				auto const n = number( );
				if( not n ) {
					return std::nullopt;
				}
				result += *n * unit;
			}
			return negative ? -result : result;
		}

		std::optional<YearlyChange> change( ) {
			auto result = YearlyChange{ };
			if( not skip( ',' ) ) {
				return std::nullopt;
			}
			if( skip( 'M' ) ) {
				result.kind = 'M';
				auto const month = number( );
				auto const week = skip( '.' ) ? number( ) : std::nullopt;
				auto const day = skip( '.' ) ? number( ) : std::nullopt;
				if( not month or not week or not day or *month < 1 or *month > 12 or
				    *week < 1 or *week > 5 or *day > 6 ) {
					return std::nullopt;
				}
				result.month = *month;
				result.week = *week;
				result.day = *day;
			} else {
				result.kind = skip( 'J' ) ? 'J' : 'N';
				auto const day = number( );
				if( not day or *day > 365 or ( result.kind == 'J' and *day < 1 ) ) {
					return std::nullopt;
				}
				result.day = *day;
			}
			if( skip( '/' ) ) {
				auto const t = time( );
				if( not t ) {
					return std::nullopt;
				}
				result.time = *t;
			}
			return result;
		}

	public:
		explicit RuleReader( std::string_view t )
		  : text( t ) {}

		std::optional<Rule> read( ) {
			auto result = Rule{ };
			auto standard_name = name( );
			// These are how far behind UTC it is
			auto const behind = standard_name ? time( ) : std::nullopt;
			if( not behind ) {
				return std::nullopt;
			}
			result.standard =
			  LocalType{ -*behind, false, std::move( *standard_name ) };
			if( text.empty( ) ) {
				return result;
			}
			auto daylight_name = name( );
			if( not daylight_name ) {
				return std::nullopt;
			}
			auto offset = result.standard.offset + 3600;
			if( not text.empty( ) and text.front( ) != ',' ) {
				auto const t = time( );
				if( not t ) {
					return std::nullopt;
				}
				offset = -*t;
			}
			result.daylight = LocalType{ offset, true, std::move( *daylight_name ) };
			auto const to_daylight = change( );
			auto const to_standard = to_daylight ? change( ) : std::nullopt;
			if( not to_standard or not text.empty( ) ) {
				return std::nullopt;
			}
			result.to_daylight = *to_daylight;
			result.to_standard = *to_standard;
			return result;
		}
	};

	struct Zone {
		std::string name{ };
		// changes[n] is when types[of_change[n]] starts, in order.  Before the
		// first it is types[0]
		std::vector<LocalType> types{ };
		std::vector<std::int64_t> changes{ };
		std::vector<std::uint8_t> of_change{ };
		std::optional<Rule> rule{ };

		[[nodiscard]] Span at( std::int64_t time ) const {
			auto const next = static_cast<std::size_t>(
			  std::upper_bound( changes.begin( ), changes.end( ), time ) -
			  changes.begin( ) );
			auto result = Span{ };
			result.type = next == 0 ? &types[0] : &types[of_change[next - 1]];
			if( next > 0 ) {
				result.first = changes[next - 1];
			}
			if( next < changes.size( ) ) {
				result.last = changes[next];
			} else if( rule ) {
				auto const later = rule->at( time );
				result.last = later.last;
				result.type = later.type;
				result.first = std::max( result.first, later.first );
			}
			return result;
		}
	};

	class FileReader {
		std::string_view bytes;
		bool ok = true;

	public:
		explicit FileReader( std::string_view b )
		  : bytes( b ) {}

		explicit operator bool( ) const {
			return ok;
		}

		std::string_view take( std::size_t count ) {
			if( count > bytes.size( ) ) {
				ok = false;
				bytes = { };
				return { };
			}
			auto const result = bytes.substr( 0, count );
			bytes.remove_prefix( count );
			return result;
		}

		// A big endian number
		std::int64_t number( std::size_t size ) {
			auto const text = take( size );
			auto result = std::uint64_t{ 0 };
			for( auto const c : text ) {
				result = ( result << 8U ) | static_cast<unsigned char>( c );
			}
			if( size == 4 ) {
				return static_cast<std::int32_t>(
				  static_cast<std::uint32_t>( result ) );
			}
			return static_cast<std::int64_t>( result );
		}

		std::string_view rest( ) const {
			return bytes;
		}
	};

	struct Header {
		char version = 0;
		std::size_t utc_count = 0;
		std::size_t standard_count = 0;
		std::size_t leap_count = 0;
		std::size_t change_count = 0;
		std::size_t type_count = 0;
		std::size_t name_size = 0;

		[[nodiscard]] std::size_t data_size( std::size_t time_size ) const {
			return change_count * ( time_size + 1 ) + type_count * 6 + name_size +
			       leap_count * ( time_size + 4 ) + standard_count + utc_count;
		}
	};

	std::optional<Header> read_header( FileReader &file ) {
		if( file.take( 4 ) != "TZif" ) {
			return std::nullopt;
		}
		auto result = Header{ };
		auto const version = file.take( 16 );
		for( auto *count : { &result.utc_count,
		                     &result.standard_count,
		                     &result.leap_count,
		                     &result.change_count,
		                     &result.type_count,
		                     &result.name_size } ) {
			auto const n = file.number( 4 );
			// No file is near this, and sizes cannot overflow
			if( n < 0 or n > 1000000 ) {
				return std::nullopt;
			}
			*count = static_cast<std::size_t>( n );
		}
		if( not file or result.type_count == 0 or result.type_count > 256 ) {
			return std::nullopt;
		}
		result.version = version[0];
		return result;
	}

	std::unique_ptr<Zone> parse_zone( std::string name, std::string_view bytes ) {
		auto file = FileReader( bytes );
		auto header = read_header( file );
		auto time_size = std::size_t{ 4 };
		if( header and header->version != 0 ) {
			// The same again follows, with 64 bit times
			(void)file.take( header->data_size( 4 ) );
			header = read_header( file );
			time_size = 8;
		}
		if( not header ) {
			return nullptr;
		}
		auto result = std::make_unique<Zone>( );
		result->name = std::move( name );
		auto changes = std::vector<std::int64_t>{ };
		for( std::size_t n = 0; n < header->change_count; ++n ) {
			changes.push_back( file.number( time_size ) );
		}
		auto const of_change = file.take( header->change_count );
		struct RawType {
			std::int64_t offset;
			bool is_daylight;
			std::size_t name;
		};
		auto raw = std::vector<RawType>{ };
		for( std::size_t n = 0; n < header->type_count; ++n ) {
			auto const offset = file.number( 4 );
			auto const is_daylight = file.number( 1 ) != 0;
			raw.push_back(
			  { offset, is_daylight, static_cast<std::size_t>( file.number( 1 ) ) } );
		}
		auto const names = file.take( header->name_size );
		(void)file.take( header->leap_count * ( time_size + 4 ) +
		                 header->standard_count + header->utc_count );
		if( not file or not std::is_sorted( changes.begin( ), changes.end( ) ) ) {
			return nullptr;
		}
		for( auto const &r : raw ) {
			if( r.name >= names.size( ) or r.offset <= -26 * 3600 or
			    r.offset >= 26 * 3600 ) {
				return nullptr;
			}
			auto const abbreviation = names.substr( r.name );
			result->types.push_back( { r.offset,
			                           r.is_daylight,
			                           std::string( abbreviation.substr(
			                             0, abbreviation.find( '\0' ) ) ) } );
		}
		// Only the changes that change something
		auto const *current = &result->types[0];
		for( std::size_t n = 0; n < changes.size( ); ++n ) {
			auto const type = static_cast<std::uint8_t>( of_change[n] );
			if( type >= result->types.size( ) ) {
				return nullptr;
			}
			if( result->types[type] != *current ) {
				result->changes.push_back( changes[n] );
				result->of_change.push_back( type );
				current = &result->types[type];
			}
		}
		if( time_size == 8 ) {
			auto text = file.rest( );
			if( not text.empty( ) and text.front( ) == '\n' ) {
				text.remove_prefix( 1 );
				text = text.substr( 0, text.find( '\n' ) );
				if( not text.empty( ) ) {
					result->rule = RuleReader( text ).read( );
					if( not result->rule ) {
						return nullptr;
					}
				}
			}
		}
		return result;
	}

	std::optional<std::string> read_file( std::string const &path ) {
		struct stat info{ };
		if( stat( path.c_str( ), &info ) != 0 or not S_ISREG( info.st_mode ) ) {
			return std::nullopt;
		}
		auto *const file = std::fopen( path.c_str( ), "rb" );
		if( not file ) {
			return std::nullopt;
		}
		auto result = std::string{ };
		char buffer[4096];
		while( auto const count =
		         std::fread( buffer, 1, sizeof( buffer ), file ) ) {
			result.append( buffer, count );
		}
		std::fclose( file );
		return result;
	}

	// Where the zone files are, or "" when there are none.  TZDIR says so for the
	// C library too
	std::string const &directory( ) {
		static auto const result = [] {
			auto const *const chosen = std::getenv( "TZDIR" );
			for( auto const *path : { chosen,
			                          "/usr/share/zoneinfo",
			                          "/usr/lib/zoneinfo",
			                          "/usr/share/lib/zoneinfo",
			                          "/etc/zoneinfo" } ) {
				struct stat info{ };
				if( path and *path != 0 and stat( path, &info ) == 0 and
				    S_ISDIR( info.st_mode ) ) {
					return std::string( path );
				}
			}
			return std::string{ };
		}( );
		return result;
	}

	// Whether a name can only be of a file in the directory
	bool is_zone_name( std::string_view name ) {
		if( name.empty( ) or name.front( ) == '/' ) {
			return false;
		}
		while( not name.empty( ) ) {
			auto const part = name.substr( 0, name.find( '/' ) );
			if( part.empty( ) or part.front( ) == '.' ) {
				return false;
			}
			name.remove_prefix( std::min( part.size( ) + 1, name.size( ) ) );
		}
		return true;
	}

	// Calls work with each link in the database's source: the zone and the other
	// name for it.  Some systems have files only for the names in use today, and
	// this has the old ones, such as US/Eastern, too
	template<typename Work>
	void each_link( Work work ) {
		auto const source = read_file( directory( ) + "/tzdata.zi" );
		auto rest = source ? std::string_view( *source ) : std::string_view( );
		while( not rest.empty( ) ) {
			auto line = rest.substr( 0, rest.find( '\n' ) );
			rest.remove_prefix( std::min( line.size( ) + 1, rest.size( ) ) );
			if( not line.starts_with( "L " ) ) {
				continue;
			}
			line.remove_prefix( 2 );
			if( auto const space = line.find( ' ' );
			    space != std::string_view::npos ) {
				work( line.substr( 0, space ), line.substr( space + 1 ) );
			}
		}
	}

	// The zone of a name, which is kept until the program ends, or null
	Zone const *find_zone( std::string const &name ) {
		// Never destroyed, as other threads can still use zones when Main ends
		static auto &mutex = *new std::mutex{ };
		static auto &zones = *new std::map<std::string, std::unique_ptr<Zone>>{ };
		auto const lock = std::lock_guard( mutex );
		if( auto const pos = zones.find( name ); pos != zones.end( ) ) {
			return pos->second.get( );
		}
		if( not is_zone_name( name ) ) {
			return nullptr;
		}
		auto bytes = read_file( directory( ) + "/" + name );
		if( not bytes ) {
			auto target = std::string{ };
			each_link( [&]( std::string_view zone, std::string_view link ) {
				if( link == name and is_zone_name( zone ) ) {
					target = zone;
				}
			} );
			if( not target.empty( ) ) {
				bytes = read_file( directory( ) + "/" + target );
			}
		}
		auto zone = bytes ? parse_zone( name, *bytes ) : nullptr;
		if( not zone ) {
			return nullptr;
		}
		return ( zones[name] = std::move( zone ) ).get( );
	}

	// The name of the zone that this computer, or TZ, is set to, or ""
	std::string current_name( ) {
		if( auto const *tz = std::getenv( "TZ" ); tz ) {
			auto name = std::string_view( tz );
			if( name.starts_with( ':' ) ) {
				name.remove_prefix( 1 );
			}
			if( auto const pos = name.find( "/zoneinfo/" );
			    pos != std::string_view::npos ) {
				name.remove_prefix( pos + 10 );
			}
			// An empty one means UTC to the C library
			return name.empty( ) ? "Etc/UTC" : std::string( name );
		}
		char target[4096];
		if( auto const size =
		      readlink( "/etc/localtime", target, sizeof( target ) );
		    size > 0 ) {
			auto const path =
			  std::string_view( target, static_cast<std::size_t>( size ) );
			if( auto const pos = path.find( "/zoneinfo/" );
			    pos != std::string_view::npos ) {
				return std::string( path.substr( pos + 10 ) );
			}
		}
		if( auto const text = read_file( "/etc/timezone" ); text ) {
			return text->substr( 0, text->find_first_of( " \t\r\n" ) );
		}
		return { };
	}

	void add_names( std::string const &prefix, std::vector<std::string> &names ) {
		auto const path = directory( ) + "/" + prefix;
		auto *const dir = opendir( path.c_str( ) );
		if( not dir ) {
			return;
		}
		while( auto const *entry = readdir( dir ) ) {
			auto const name = std::string( entry->d_name );
			// The same zones again, and names for the system's own
			if( name.front( ) == '.' or
			    ( prefix.empty( ) and
			      ( name == "posix" or name == "right" or name == "posixrules" or
			        name == "localtime" ) ) ) {
				continue;
			}
			struct stat info{ };
			if( stat( ( path + name ).c_str( ), &info ) != 0 ) {
				continue;
			}
			if( S_ISDIR( info.st_mode ) ) {
				add_names( prefix + name + "/", names );
			} else if( auto *const file =
			             std::fopen( ( path + name ).c_str( ), "rb" );
			           file ) {
				char magic[4];
				if( std::fread( magic, 1, 4, file ) == 4 and
				    std::memcmp( magic, "TZif", 4 ) == 0 ) {
					names.push_back( prefix + name );
				}
				std::fclose( file );
			}
		}
		closedir( dir );
	}

	std::vector<std::string> const &zone_names( ) {
		static auto const &result = *[] {
			auto *const names = new std::vector<std::string>{ };
			if( not directory( ).empty( ) ) {
				add_names( "", *names );
				each_link( [&]( std::string_view, std::string_view link ) {
					names->emplace_back( link );
				} );
				std::sort( names->begin( ), names->end( ) );
				names->erase( std::unique( names->begin( ), names->end( ) ),
				              names->end( ) );
			}
			return names;
		}( );
		return result;
	}

	std::string database_version( ) {
		// Where macOS has it
		if( auto const text = read_file( directory( ) + "/+VERSION" ); text ) {
			return text->substr( 0, text->find_first_of( " \t\r\n" ) );
		}
		// The first line is such as # version 2026c
		constexpr auto start = std::string_view( "# version " );
		if( auto const text = read_file( directory( ) + "/tzdata.zi" );
		    text and text->starts_with( start ) ) {
			return text->substr( start.size( ), text->find( '\n' ) - start.size( ) );
		}
		return { };
	}
#endif
} // namespace

#if not defined( BASICALLY_ZONES_FROM_CHRONO )
// Finds a zone, which lasts as long as the program, by its name
BASICALLY_EXPORT std::int32_t basically_zone_find( char const *name,
                                                   void const **zone ) {
	try {
		if( directory( ).empty( ) ) {
			return no_database;
		}
		auto const *const result = find_zone( name );
		if( not result ) {
			return not_found;
		}
		*zone = result;
		return found;
	} catch( ... ) { return not_found; }
}

BASICALLY_EXPORT std::int32_t basically_zone_current( void const **zone ) {
	try {
		return basically_zone_find( current_name( ).c_str( ), zone );
	} catch( ... ) { return not_found; }
}

BASICALLY_EXPORT std::int64_t
basically_zone_name( void const *zone, char *units, std::int64_t capacity ) {
	return copy_text( static_cast<Zone const *>( zone )->name, units, capacity );
}

// What a zone does at a time, in seconds since 1970: from when until when,
// seconds ahead of UTC, whether that is daylight saving, and its abbreviation,
// whose size is the result.  It is -1 when it is not known
BASICALLY_EXPORT std::int64_t
basically_zone_info( void const *zone, std::int64_t time, std::int64_t *first,
                     std::int64_t *last, std::int64_t *offset,
                     std::int64_t *is_daylight, char *units,
                     std::int64_t capacity ) {
	// Years past this do not matter, and what is worked out cannot overflow
	constexpr std::int64_t limit = std::int64_t{ 1 } << 55U;
	try {
		auto const span = static_cast<Zone const *>( zone )->at(
		  std::clamp( time, -limit, limit ) );
		*first = span.first;
		*last = span.last;
		*offset = span.type->offset;
		*is_daylight = span.type->is_daylight ? 1 : 0;
		return copy_text( span.type->abbreviation, units, capacity );
	} catch( ... ) { return -1; }
}

// The names of the zones, in order.  The result is the size of the name, or -1
// past the last
BASICALLY_EXPORT std::int64_t basically_zone_name_at( std::int64_t index,
                                                      char *units,
                                                      std::int64_t capacity ) {
	try {
		auto const &names = zone_names( );
		if( index < 0 or index >= static_cast<std::int64_t>( names.size( ) ) ) {
			return -1;
		}
		return copy_text(
		  names[static_cast<std::size_t>( index )], units, capacity );
	} catch( ... ) { return -1; }
}

BASICALLY_EXPORT std::int64_t basically_zone_version( char *units,
                                                      std::int64_t capacity ) {
	try {
		return copy_text( database_version( ), units, capacity );
	} catch( ... ) { return -1; }
}
#else
namespace {
	// The database, or null when the system has none
	std::chrono::tzdb const *database( ) {
		try {
			return &std::chrono::get_tzdb( );
		} catch( ... ) { return nullptr; }
	}
} // namespace

BASICALLY_EXPORT std::int32_t basically_zone_find( char const *name,
                                                   void const **zone ) {
	auto const *const db = database( );
	if( not db ) {
		return no_database;
	}
	try {
		*zone = db->locate_zone( name );
		return found;
	} catch( ... ) { return not_found; }
}

BASICALLY_EXPORT std::int32_t basically_zone_current( void const **zone ) {
	auto const *const db = database( );
	if( not db ) {
		return no_database;
	}
	try {
		*zone = db->current_zone( );
		return found;
	} catch( ... ) { return not_found; }
}

BASICALLY_EXPORT std::int64_t
basically_zone_name( void const *zone, char *units, std::int64_t capacity ) {
	return copy_text(
	  static_cast<std::chrono::time_zone const *>( zone )->name( ),
	  units,
	  capacity );
}

BASICALLY_EXPORT std::int64_t
basically_zone_info( void const *zone, std::int64_t time, std::int64_t *first,
                     std::int64_t *last, std::int64_t *offset,
                     std::int64_t *is_daylight, char *units,
                     std::int64_t capacity ) {
	try {
		auto const info =
		  static_cast<std::chrono::time_zone const *>( zone )->get_info(
		    std::chrono::sys_seconds( std::chrono::seconds( time ) ) );
		*first = info.begin.time_since_epoch( ).count( );
		*last = info.end.time_since_epoch( ).count( );
		*offset = info.offset.count( );
		*is_daylight = info.save.count( ) != 0 ? 1 : 0;
		return copy_text( info.abbrev, units, capacity );
	} catch( ... ) { return -1; }
}

BASICALLY_EXPORT std::int64_t basically_zone_name_at( std::int64_t index,
                                                      char *units,
                                                      std::int64_t capacity ) {
	auto const *const db = database( );
	if( not db or index < 0 ) {
		return -1;
	}
	auto const n = static_cast<std::size_t>( index );
	if( n < db->zones.size( ) ) {
		return copy_text( db->zones[n].name( ), units, capacity );
	}
	if( n - db->zones.size( ) < db->links.size( ) ) {
		return copy_text(
		  db->links[n - db->zones.size( )].name( ), units, capacity );
	}
	return -1;
}

BASICALLY_EXPORT std::int64_t basically_zone_version( char *units,
                                                      std::int64_t capacity ) {
	auto const *const db = database( );
	return db ? copy_text( db->version, units, capacity ) : -1;
}
#endif
