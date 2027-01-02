# Builds the language server in lsp/ and runs a session through it
# Arguments: COMPILER, STD_DIR, SOURCE, WORK_DIR
file( REMOVE_RECURSE "${WORK_DIR}" )
file( MAKE_DIRECTORY "${WORK_DIR}" )

execute_process( COMMAND "${COMPILER}" --std-dir "${STD_DIR}" -o "${WORK_DIR}/basically_lsp" "${SOURCE}"
								 ERROR_VARIABLE errors
								 RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "the server did not compile:\n${errors}" )
endif()

# Adds a message to a file of the session.  The text has to be ASCII
function( message_to file body )
	string( LENGTH "${body}" length )
	file( APPEND "${WORK_DIR}/${file}" "Content-Length: ${length}\r\n\r\n${body}" )
endfunction()

set( uri "file://${WORK_DIR}/with%20space.bas" )
message_to( start [[{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"capabilities":{}}}]] )
message_to( start "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":{\"uri\":\"${uri}\",\"text\":\"function Main()\\n\\t_ = missing\\nendfunction\\n\"}}}" )
message_to( start "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"textDocument/completion\",\"params\":{\"textDocument\":{\"uri\":\"${uri}\"},\"position\":{\"line\":1,\"character\":12}}}" )
message_to( fix "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didChange\",\"params\":{\"textDocument\":{\"uri\":\"${uri}\"},\"contentChanges\":[{\"text\":\"function Main()\\nendfunction\\n\"}]}}" )
message_to( end [[{"jsonrpc":"2.0","id":"last","method":"shutdown"}]] )
message_to( end [[{"jsonrpc":"2.0","method":"exit"}]] )

# A check waits for the input to pause, so the messages are sent apart
execute_process( COMMAND sh -c "cat start; sleep 5; cat fix; sleep 5; cat end"
								 COMMAND "${WORK_DIR}/basically_lsp" "--compiler=${COMPILER}" "--std-dir=${STD_DIR}"
								 WORKING_DIRECTORY "${WORK_DIR}"
								 OUTPUT_VARIABLE out
								 ERROR_VARIABLE errors
								 RESULT_VARIABLE result
								 TIMEOUT 120 )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "the server failed with ${result}:\n${errors}\n${out}" )
endif()

foreach( expected IN ITEMS
				 [["textDocumentSync"]]
				 "\"uri\":\"${uri}\""
				 [["range":{"start":{"line":1,"character":5},"end":{"line":1,"character":12}}]]
				 "missing is not declared"
				 [["label":"Main","kind":3]]
				 [["diagnostics":[]}]]
				 [["id":"last","result":null]] )
	string( FIND "${out}" "${expected}" found )
	if( found EQUAL -1 )
		message( FATAL_ERROR "the server did not send ${expected}:\n${out}" )
	endif()
endforeach()
