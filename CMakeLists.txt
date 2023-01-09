cmake_minimum_required( VERSION 3.16 )
project( basically
         VERSION "0.1.0"
         DESCRIPTION "Basic Language Compiler"
         HOMEPAGE_URL "https://github.com/beached/basically"
         LANGUAGES C CXX
         )

set( CMAKE_CXX_STANDARD 20 CACHE STRING "The C++ standard whose features are requested." )

include( cmake/test_compiler_options.cmake )
add_subdirectory( extern )

#set( Boost_NO_WARN_NEW_VERSIONS ON )

#find_package( Boost COMPONENTS system container REQUIRED )
find_package( fmt CONFIG REQUIRED )
find_package( LLVM CONFIG REQUIRED )

list( APPEND CMAKE_MODULE_PATH "${LLVM_CMAKE_DIR}" )
include( HandleLLVMOptions )
add_definitions( ${LLVM_DEFINITIONS} )

include_directories( "${CMAKE_SOURCE_DIR}/include" )

set( SOURCE_FILES
     src/daw/basically.cpp
     src/daw/basically/generate_code.cpp
     src/daw/basically/generate_code/block.cpp
     src/daw/basically/generate_code/expression_assignment.cpp
     src/daw/basically/generate_code/expression_function_call.cpp
     src/daw/basically/generate_code/expression_operator_call.cpp
     src/daw/basically/generate_code/expression_value_bool.cpp
     src/daw/basically/generate_code/expression_value_float.cpp
     src/daw/basically/generate_code/expression_value_integer.cpp
     src/daw/basically/generate_code/expression_value_string.cpp
     src/daw/basically/generate_code/identifier.cpp
     src/daw/basically/generate_code/statement_alias.cpp
     src/daw/basically/generate_code/statement_break.cpp
     src/daw/basically/generate_code/statement_class.cpp
     src/daw/basically/generate_code/statement_function_builtin.cpp
     src/daw/basically/generate_code/statement_function_user.cpp
     src/daw/basically/generate_code/statement_if_else_endif.cpp
     src/daw/basically/generate_code/statement_let.cpp
     src/daw/basically/generate_code/statement_loop_do_while.cpp
     src/daw/basically/generate_code/statement_loop_for.cpp
     src/daw/basically/generate_code/statement_loop_for_each.cpp
     src/daw/basically/generate_code/statement_loop_loop_loopend.cpp
     src/daw/basically/generate_code/statement_loop_while_wend.cpp
     src/daw/basically/generate_code/statement_operator.cpp
     src/daw/basically/generate_code/statement_return.cpp
     src/daw/basically/lexer.cpp
     src/daw/basically/parser.cpp
     )

add_executable( ${PROJECT_NAME} ${SOURCE_FILES} )
target_compile_features( ${PROJECT_NAME} INTERFACE cxx_std_20 )
target_include_directories( ${PROJECT_NAME} PRIVATE ${LLVM_INCLUDE_DIRS} )
llvm_map_components_to_libnames( llvm_libs Support Core IRReader )
target_link_libraries( ${PROJECT_NAME} PRIVATE
                       daw::daw-header-libraries
                       fmt::fmt
                       ${llvm_libs}
                       )

