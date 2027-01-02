' A language server for Basically.  It reports errors and warnings as a file is
' edited, and completes names, by running `basically` on the text the editor
' has.
'
'   basically_lsp [--compiler=path] [--std-dir=directory]
'
' It speaks the Language Server Protocol on standard input and output
import std.algorithm
import std.hash_map
import std.json
import std.process

' ---------------------------------------------------------------- C functions

class PollFd layout c
	var file as Int32
	var events as Int16
	var returned as Int16
endclass

declare function PollFile lib "c" alias "poll" ( files as PollFd mutable, count as UInt64, milliseconds as Int32 ) as Int32
declare function ReadFile lib "c" alias "read" ( file as Int32, bytes as Byte[] mutable, count as UInt64 ) as Int64

' ---------------------------------------------------------- What is received

class TextDocument
	var uri = ""
	var text as Optional( of String )
endclass

class ContentChange
	var text = ""
endclass

class General
	var positionEncodings as Optional( of String[] )
endclass

class Capabilities
	var general as Optional( of General )
endclass

class CursorPosition
	var line = 0
	var character = 0
endclass

class Params
	var textDocument as Optional( of TextDocument )
	var contentChanges as Optional( of ContentChange[] )
	var capabilities as Optional( of Capabilities )
	var position as Optional( of CursorPosition )
endclass

' A message, with its id as the JSON it was sent as, to send back unchanged
class Message
	var id as String
	var method as String
	var params as String
endclass

' ------------------------------------------------- What the compiler reports

class Problem
	var file = ""
	var line = 0
	var column = 0
	var severity = ""
	var message = ""
endclass

class Report
	var diagnostics as Problem[]
endclass

' What the compiler offers where something is being typed
class Offer
	var label = ""
	var kind = ""
	var detail = ""
endclass

class Offers
	var completions as Offer[]
endclass

' -------------------------------------------------------------- What is sent

class CompletionItem
	var label as String
	var kind as Int64
	var detail as String
endclass

class CompletionList
	var isIncomplete as Boolean
	var items as CompletionItem[]
endclass

class Position
	var line as Int64
	var character as Int64
endclass

class Range
	var start as Position
	@std.json.name( "end" ) var finish as Position
endclass

class Diagnostic
	var range as Range
	var severity as Int64
	var source as String
	var message as String
endclass

class PublishParams
	var uri as String
	var diagnostics as Diagnostic[]
endclass

class Publish
	var jsonrpc as String
	var method as String
	var params as PublishParams
endclass

class LogParams
	var type as Int64
	var message as String
endclass

class Log
	var jsonrpc as String
	var method as String
	var params as LogParams
endclass

' A Byte converts only to and from the 8 bit types
function Code( b as Byte ) as Int64
	return ( b as UInt8 ) as Int64
endfunction

function ToByte( code as Int64 ) as Byte
	return ( code as UInt8 ) as Byte
endfunction

' ----------------------------------------------------------------- Transport

unsafe function Send( readonly body as String )
	var bytes = std.as_bytes( body )
	var length = bytes.size( )
	std.io.out.write( "Content-Length: " + String( length ) + "\r\n\r\n" + body )
endfunction

unsafe function Respond( readonly id as String, readonly result as String )
	Send( $"{{\"jsonrpc\":\"2.0\",\"id\":{id},\"result\":{result}}}" )
endfunction

unsafe function RespondError( readonly id as String, code as Int64, readonly message as String )
	Send( "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"error\":{\"code\":" + String( code ) +
	      ",\"message\":" + std.json.to_json( message ) + "}}" )
endfunction

' Shown to the person using the editor
unsafe function ShowError( readonly message as String )
	Send( std.json.to_json( Log( "2.0", "window/showMessage", LogParams( 1, message ) ) ) )
endfunction

' Splits standard input into the bodies of messages
class Input
	private var buffer as Byte[]

	' Reads what there is, waiting for some.  false at the end of the input
	unsafe function fill( ) as Boolean
		var chunk as Byte[]
		chunk.resize( 65536 )
		var count = ReadFile( 0 as Int32, chunk, 65536 as UInt64 )
		if count <= 0 then
			return false
		endif
		buffer.append_all( chunk.slice( 0, count ) )
		return true
	endfunction

	' The body of the next message that has all arrived
	unsafe function next_body( ) as Optional( of Byte[] )
		var headers_end = -1
		for i = 0 to buffer.size( ) - 3
			if Code( buffer[i] ) = 13 and Code( buffer[i + 1] ) = 10 and Code( buffer[i + 2] ) = 13 and Code( buffer[i + 3] ) = 10 then
				headers_end = i
				break
			endif
		next
		if headers_end < 0 then
			return Optional( of Byte[] )( )
		endif
		var length = ContentLength( buffer.slice( 0, headers_end ) )
		var first = headers_end + 4
		if buffer.size( ) - first < length then
			return Optional( of Byte[] )( )
		endif
		var body = buffer.slice( first, length )
		buffer.remove( 0, first + length )
		return std.some( body )
	endfunction
endclass

function ContentLength( readonly headers as Byte[] ) as Int64
	readonly var name_text = "Content-Length:"
	readonly var name = std.as_bytes( name_text )
	for i = 0 to headers.size( ) - name.size( ) + 1
		if std.algorithm.starts_with( headers.slice( i ), name ) then
			var at = i + name.size( )
			while at < headers.size( ) and Code( headers[at] ) = 32
				at = at + 1
			wend
			var length = 0
			_ = std.numeric.from_chars( headers, length, at )
			return length
		endif
	next
	return 0
endfunction

' true when more input arrives within the time
unsafe function InputWaiting( milliseconds as Int64 ) as Boolean
	var input as PollFd
	input.file = 0 as Int32
	input.events = 1 as Int16      ' POLLIN
	return PollFile( input, 1 as UInt64, milliseconds as Int32 ) <> 0 as Int32
endfunction

' The members of a message.  Those it does not have are empty
function ReadMessage( readonly body as Byte[] ) as Message
	var message as Message
	var reader = std.json.Reader( body.view( ) )
	reader.begin_object( )
	while reader.has_member( )
		var key = reader.read_key( )
		var start = reader.position( )
		if key = "method" then
			message.method = reader.read_string( )
		else
			reader.skip( )
			var text = std.try_decode_utf8( body.slice( start, reader.position( ) - start ) ).value_or( "" )
			if key = "id" then
				message.id = text
			elseif key = "params" then
				message.params = text
			endif
		endif
	wend
	return message
endfunction

' ---------------------------------------------------------------------- URIs

function HexValue( c as Int64 ) as Int64
	if c >= 48 and c <= 57 then
		return c - 48
	elseif c >= 65 and c <= 70 then
		return c - 55
	elseif c >= 97 and c <= 102 then
		return c - 87
	endif
	return -1
endfunction

' The path of a file: URI, or empty for one that is not of a file
function PathOfUri( readonly uri as String ) as String
	readonly var bytes = std.as_bytes( uri )
	readonly var scheme_text = "file://"
	readonly var scheme = std.as_bytes( scheme_text )
	if not std.algorithm.starts_with( bytes, scheme ) then
		return ""
	endif
	var path as Byte[]
	var i = scheme.size( )
	while i < bytes.size( )
		if Code( bytes[i] ) = 37 and i + 2 < bytes.size( ) then      ' %
			var high = HexValue( Code( bytes[i + 1] ) )
			var low = HexValue( Code( bytes[i + 2] ) )
			if high >= 0 and low >= 0 then
				path.append( ToByte( high * 16 + low ) )
				i = i + 3
				continue
			endif
		endif
		path.append( bytes[i] )
		i = i + 1
	wend
	return std.try_decode_utf8( path ).value_or( "" )
endfunction

' true for the bytes that a URI's path can have as they are
function IsUriByte( c as Int64 ) as Boolean
	return ( c >= 97 and c <= 122 ) or ( c >= 65 and c <= 90 ) or ( c >= 48 and c <= 57 ) or c = 47 or c = 45 or c = 46 or c = 95 or c = 126
endfunction

function UriOfPath( readonly path as String ) as String
	readonly var digits_text = "0123456789ABCDEF"
	readonly var digits = std.as_bytes( digits_text )
	var uri as Byte[]
	readonly var scheme = "file://"
	foreach b in std.as_bytes( scheme )
		uri.append( b )
	next
	foreach b in std.as_bytes( path )
		var c = Code( b )
		if IsUriByte( c ) then
			uri.append( b )
		else
			uri.append( ToByte( 37 ) )
			uri.append( digits[c / 16] )
			uri.append( digits[c % 16] )
		endif
	next
	return std.try_decode_utf8( uri ).value_or( "" )
endfunction

' ----------------------------------------------------------------- Positions

function LinesOf( readonly text as String ) as Byte[][]
	var lines as Byte[][]
	var line as Byte[]
	foreach b in std.as_bytes( text )
		if Code( b ) = 10 then
			lines.append( line )
			line.resize( 0 )
		elseif Code( b ) <> 13 then
			line.append( b )
		endif
	next
	lines.append( line )
	return lines
endfunction

function IsWordByte( c as Int64 ) as Boolean
	return ( c >= 97 and c <= 122 ) or ( c >= 65 and c <= 90 ) or ( c >= 48 and c <= 57 ) or c = 95 or c >= 128
endfunction

' The position of a byte of a line in the units the editor counts in: bytes of
' UTF-8, or units of UTF-16
function CharacterAt( readonly line as Byte[], offset as Int64, utf8 as Boolean ) as Int64
	if utf8 then
		return offset
	endif
	var units = 0
	for i = 0 to offset
		var c = Code( line[i] )
		if c < 128 or c >= 192 then
			units = units + 1
		endif
		if c >= 240 then
			units = units + 1
		endif
	next
	return units
endfunction

' The compiler gives where something starts, with lines and columns from 1 and
' 0 for one it does not know.  The editor is given a range from 0: the word
' there, or the whole line
function RangeOf( readonly lines as Byte[][], readonly problem as Problem, utf8 as Boolean ) as Range
	var number = 0
	if problem.line > 0 and problem.line <= lines.size( ) then
		number = problem.line - 1
	endif
	readonly var line = lines[number]
	var first = 0
	var last = line.size( )
	if problem.column > 0 and problem.column <= line.size( ) then
		first = problem.column - 1
		last = first
		while last < line.size( ) and IsWordByte( Code( line[last] ) )
			last = last + 1
		wend
		if last = first then
			last = first + 1
		endif
	else
		while first < line.size( ) and ( Code( line[first] ) = 9 or Code( line[first] ) = 32 )
			first = first + 1
		wend
	endif
	return Range( Position( number, CharacterAt( line, first, utf8 ) ),
	              Position( number, CharacterAt( line, last, utf8 ) ) )
endfunction

' The number the protocol has for a kind of completion
function ItemKind( readonly kind as String ) as Int64
	if kind = "method" then
		return 2
	elseif kind = "function" then
		return 3
	elseif kind = "field" then
		return 5
	elseif kind = "variable" then
		return 6
	elseif kind = "class" then
		return 7
	elseif kind = "module" then
		return 9
	elseif kind = "enum" then
		return 13
	elseif kind = "keyword" then
		return 14
	elseif kind = "constant" then
		return 21
	endif
	return 1
endfunction

' The compiler's column, which counts bytes from 1, of a position of the editor
function ColumnAt( readonly line as Byte[], character as Int64, utf8 as Boolean ) as Int64
	var offset = 0
	var units = 0
	while offset < line.size( ) and units < character
		if utf8 then
			units = units + 1
			offset = offset + 1
		else
			if Code( line[offset] ) >= 240 then
				units = units + 2
			else
				units = units + 1
			endif
			offset = offset + 1
			while offset < line.size( ) and Code( line[offset] ) >= 128 and Code( line[offset] ) < 192
				offset = offset + 1
			wend
		endif
	wend
	return offset + 1
endfunction

' -------------------------------------------------------------------- Server

class Document
	var path as String
	var text as String
	var changed as Boolean
	' The other files its last check reported something in
	var others as String[]
endclass

class Server
	var compiler = "basically"
	var std_directory = ""
	var utf8 = false
	var stopping = false
	var documents as std.HashMap( of String, Document )

	unsafe function publish( readonly uri as String, readonly lines as Byte[][], readonly problems as Problem[] )
		var diagnostics as Diagnostic[]
		foreach problem in problems
			var severity = 1
			if problem.severity = "warning" then
				severity = 2
			endif
			diagnostics.append( Diagnostic( RangeOf( lines, problem, utf8 ), severity, "basically", problem.message ) )
		next
		Send( std.json.to_json( Publish( "2.0", "textDocument/publishDiagnostics", PublishParams( uri, diagnostics ) ) ) )
	endfunction

	' Removes what was reported in a file
	unsafe function clear( readonly uri as String )
		var lines as Byte[][]
		var problems as Problem[]
		publish( uri, lines, problems )
	endfunction

	' The compiler, to be run on the text the editor has of a document
	function command_for( readonly document as Document, readonly what as String ) as std.process.Command
		var command = std.process.Command( compiler )
		command.arguments.append( what )
		command.arguments.append( "--stdin-file=" + document.path )
		if std_directory <> "" then
			command.arguments.append( "--std-dir" )
			command.arguments.append( std_directory )
		endif
		command.arguments.append( document.path )
		return command
	endfunction

	unsafe function problems_of( readonly document as Document ) as Optional( of Problem[] )
		var command = command_for( document, "--check=json" )
		try
			var result = std.process.run( command, document.text )
			try
				return std.some( std.json.from_json( Report, result.output ).diagnostics )
			catch( e as std.json.ParseError )
				_ = e
				ShowError( "basically did not report on " + document.path + ": " + result.errors_text( ) )
			endtry
		catch( e as std.process.ProcessError )
			ShowError( "cannot run " + compiler + ": " + e.message( ) )
		endtry
		return Optional( of Problem[] )( )
	endfunction

	unsafe function complete( readonly message as Message )
		var params = std.json.from_json( Params, message.params )
		var items as CompletionItem[]
		if params.textDocument.has_value( ) and params.position.has_value( ) then
			var uri = params.textDocument.value( ).uri
			var position = params.position.value( )
			if documents.contains( uri ) then
				var document = documents[uri]
				var lines = LinesOf( document.text )
				if position.line >= 0 and position.line < lines.size( ) then
					var column = ColumnAt( lines[position.line], position.character, utf8 )
					var place = "--complete=" + String( position.line + 1 ) + ":" + String( column )
					try
						var result = std.process.run( command_for( document, place ), document.text )
						try
							var offers = std.json.from_json( Offers, result.output )
							foreach offer in offers.completions
								items.append( CompletionItem( offer.label, ItemKind( offer.kind ), offer.detail ) )
							next
						catch( e as std.json.ParseError )
							_ = e
							ShowError( "basically did not complete in " + document.path + ": " + result.errors_text( ) )
						endtry
					catch( e as std.process.ProcessError )
						ShowError( "cannot run " + compiler + ": " + e.message( ) )
					endtry
				endif
			endif
		endif
		Respond( message.id, std.json.to_json( CompletionList( false, items ) ) )
	endfunction

	unsafe function check( readonly uri as String )
		var document = documents[uri]
		var found = problems_of( document )
		if found.has_value( ) then
			readonly var problems = found.value( )
			var mine as Problem[]
			var others as std.HashMap( of String, Problem[] )
			var none as Problem[]
			foreach problem in problems
				if problem.file = document.path or problem.file = "" then
					mine.append( problem )
				else
					others.update_or_insert( problem.file, none, function( list as Problem[] mutable )
						list.append( problem )
					endfunction )
				endif
			next
			publish( uri, LinesOf( document.text ), mine )
			var reported as String[]
			foreach entry in others
				var other = UriOfPath( entry.key )
				try
					publish( other, LinesOf( std.io.read_text( entry.key ) ), entry.value )
					reported.append( other )
				catch( e as std.fs.FileSystemError )
					_ = e
					ShowError( entry.key + ": " + entry.value[0].message )
				endtry
			next
			' What was there before and is not now
			foreach old in document.others
				if not reported.contains( old ) then
					clear( old )
				endif
			next
			document.others = reported
		endif
		document.changed = false
		documents[uri] = document
	endfunction

	unsafe function check_changed( )
		foreach uri in documents.keys( )
			if documents[uri].changed then
				check( uri )
			endif
		next
	endfunction

	function has_changes( ) as Boolean
		foreach entry in documents
			if entry.value.changed then
				return true
			endif
		next
		return false
	endfunction

	unsafe function initialize( readonly message as Message )
		var params = std.json.from_json( Params, message.params )
		if params.capabilities.has_value( ) then
			var general = params.capabilities.value( ).general
			if general.has_value( ) and general.value( ).positionEncodings.has_value( ) then
				utf8 = general.value( ).positionEncodings.value( ).contains( "utf-8" )
			endif
		endif
		var encoding = "utf-16"
		if utf8 then
			encoding = "utf-8"
		endif
		' textDocumentSync 1 is the whole text with each change
		Respond( message.id, "{\"capabilities\":{\"positionEncoding\":\"" + encoding +
		         "\",\"textDocumentSync\":{\"openClose\":true,\"change\":1,\"save\":true}," +
		         "\"completionProvider\":{\"triggerCharacters\":[\".\"]}}," +
		         "\"serverInfo\":{\"name\":\"basically_lsp\"}}" )
	endfunction

	unsafe function text_document( readonly message as Message )
		var params = std.json.from_json( Params, message.params )
		if not params.textDocument.has_value( ) then
			return
		endif
		var document_id = params.textDocument.value( )
		var uri = document_id.uri
		if message.method = "textDocument/didOpen" then
			var path = PathOfUri( uri )
			if path <> "" then
				var no_files as String[]
				documents[uri] = Document( path, document_id.text.value_or( "" ), true, no_files )
			endif
			return
		endif
		if not documents.contains( uri ) then
			return
		endif
		var document = documents[uri]
		if message.method = "textDocument/didClose" then
			clear( uri )
			foreach old in document.others
				clear( old )
			next
			_ = documents.remove( uri )
			return
		endif
		if message.method = "textDocument/didChange" and params.contentChanges.has_value( ) then
			foreach change in params.contentChanges.value( )
				document.text = change.text
			next
		endif
		' A save can change what other files see, so it checks again too
		document.changed = true
		documents[uri] = document
	endfunction

	' false when the server is to end
	unsafe function handle( readonly message as Message ) as Boolean
		if message.method = "exit" then
			return false
		elseif message.method = "initialize" then
			initialize( message )
		elseif message.method = "textDocument/completion" then
			complete( message )
		elseif message.method = "shutdown" then
			stopping = true
			Respond( message.id, "null" )
		elseif message.method = "textDocument/didOpen" or message.method = "textDocument/didChange" or message.method = "textDocument/didSave" or message.method = "textDocument/didClose" then
			text_document( message )
		elseif message.id <> "" and message.method <> "" then
			RespondError( message.id, -32601, "Method not found: " + message.method )
		endif
		return true
	endfunction

	' Runs until told to exit or the input ends, and gives the exit status
	unsafe function run( ) as Int32
		var input as Input
		loop
			var body = input.next_body( )
			if body.has_value( ) then
				try
					var message = ReadMessage( body.value( ) )
					try
						if not handle( message ) then
							break
						endif
					catch( e as std.json.ParseError )
						if message.id <> "" then
							RespondError( message.id, -32602, e.message )
						endif
					endtry
				catch( e as std.json.ParseError )
					RespondError( "null", -32700, e.message )
				endtry
				continue
			endif
			' Checked once typing pauses, not for every change
			if has_changes( ) and not InputWaiting( 200 ) then
				check_changed( )
				continue
			endif
			if not input.fill( ) then
				break
			endif
		endloop
		if stopping then
			return 0 as Int32
		endif
		return 1 as Int32
	endfunction
endclass

unsafe function Main( args as String[] ) as Int32
	var server as Server
	foreach arg in args.slice( 1 )
		var bytes as Byte[]
		foreach b in std.as_bytes( arg )
			bytes.append( b )
		next
		var equals = 0
		while equals < bytes.size( ) and Code( bytes[equals] ) <> 61
			equals = equals + 1
		wend
		if equals = bytes.size( ) then
			std.io.error.write( "basically_lsp: error: unknown argument " + arg + "\n" )
			return 2 as Int32
		endif
		var name = std.try_decode_utf8( bytes.slice( 0, equals ) ).value_or( "" )
		var value = std.try_decode_utf8( bytes.slice( equals + 1 ) ).value_or( "" )
		if name = "--compiler" then
			server.compiler = value
		elseif name = "--std-dir" then
			server.std_directory = value
		else
			std.io.error.write( "basically_lsp: error: unknown argument " + arg + "\n" )
			return 2 as Int32
		endif
	next
	return server.run( )
endfunction
