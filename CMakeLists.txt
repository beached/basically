cmake_minimum_required( VERSION 3.16 )
project( basically
         VERSION "0.1.0"
         DESCRIPTION "Basic Language Compiler"
         HOMEPAGE_URL "https://github.com/beached/basically"
         LANGUAGES C CXX
         )

set( CMAKE_CXX_STANDARD 20 CACHE STRING "The C++ standard whose features are requested." )

add_subdirectory( extern )

set( Boost_NO_WARN_NEW_VERSIONS ON )

find_package( Boost COMPONENTS system REQUIRED )
#find_package( fmt CONFIG REQUIRED )
find_package( llvm CONFIG REQUIRED )


list( APPEND CMAKE_MODULE_PATH "${LLVM_CMAKE_DIR}" )
include( HandleLLVMOptions )
add_definitions( ${LLVM_DEFINITIONS} )

include_directories( "${CMAKE_SOURCE_DIR}/include" )

set( SOURCE_FILES
     src/daw/basically.cpp
     src/daw/basically/parser.cpp )

add_executable( ${PROJECT_NAME} ${SOURCE_FILES} )
target_compile_features( ${PROJECT_NAME} INTERFACE cxx_std_20 )
target_include_directories( ${PROJECT_NAME} PRIVATE ${LLVM_INCLUDE_DIRS} )
llvm_map_components_to_libnames( llvm_libs Support Core IRReader )
target_link_libraries( ${PROJECT_NAME} PRIVATE
                       Boost::headers
                       Boost::system
                       daw::daw-header-libraries
                       daw::daw-sqlite-helper
                       daw::libtemp_file
                       daw::daw-header-libraries
                       #                      fmt::fmt
                       ${llvm_libs}
                       )
