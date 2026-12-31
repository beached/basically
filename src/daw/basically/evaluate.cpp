// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/compile/evaluate.h"
#include "daw/basically/compile.h"
#include "daw/basically/compile/emit.h"
#include "daw/basically/errors.h"

#include <llvm/ExecutionEngine/Orc/ExecutionUtils.h>
#include <llvm/ExecutionEngine/Orc/LLJIT.h>
#include <llvm/IRReader/IRReader.h>
#include <llvm/Support/DynamicLibrary.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/SourceMgr.h>
#include <llvm/Support/TargetSelect.h>

#include <csignal>
#include <cstdint>
#include <cstring>
#include <format>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>

namespace daw::basically::compile {
	namespace {
		// The child's side: what the evaluation gives, and where it goes
		std::string result{ };
		int result_fd = -1;

		void write_all( std::string_view data ) {
			while( not data.empty( ) ) {
				auto const written = ::write( result_fd, data.data( ), data.size( ) );
				if( written <= 0 ) {
					return;
				}
				data.remove_prefix( static_cast<std::size_t>( written ) );
			}
		}

		[[noreturn]] void fail( std::string const &why, bool cannot = false ) {
			write_all( ( cannot ? "N" : "E" ) + why );
			::_exit( 1 );
		}

		template<typename T>
		void put( char token, T value ) {
			result.push_back( token );
			result.append( reinterpret_cast<char const *>( &value ),
			               sizeof( value ) );
		}

		// The handlers the evaluation's IR calls
		extern "C" void basically_ctfe_int( std::int64_t value, bool is_signed ) {
			put( is_signed ? 'i' : 'u', value );
		}

		extern "C" void basically_ctfe_wide_int( std::uint64_t low,
		                                         std::uint64_t high,
		                                         bool is_signed ) {
			put( is_signed ? 'I' : 'U', low );
			result.append( reinterpret_cast<char const *>( &high ), sizeof( high ) );
		}

		extern "C" void basically_ctfe_float( double value ) {
			put( 'f', value );
		}

		extern "C" void basically_ctfe_text( char const *units,
		                                     std::int64_t size ) {
			put( 't', static_cast<std::uint64_t>( size ) );
			result.append( units, static_cast<std::size_t>( size ) );
		}

		extern "C" void basically_ctfe_begin( std::int64_t count ) {
			put( '[', static_cast<std::uint64_t>( count ) );
		}

		extern "C" void basically_ctfe_object( ) {
			result.push_back( 'o' );
		}

		extern "C" void basically_ctfe_stop( char const *why, char const *caller,
		                                     bool cannot ) {
			fail( caller ? std::format( "{}, reached from {}", why, caller )
			             : std::string( why ),
			      cannot );
		}

		extern "C" void basically_ctfe_error( char const *units,
		                                      std::int64_t size ) {
			// std.compile_error: its message is the error
			write_all( "C" + std::string( units, static_cast<std::size_t>( size ) ) );
			::_exit( 1 );
		}

		extern "C" void basically_ctfe_violation( char const *units,
		                                          std::int64_t size ) {
			fail( "it reached a precondition violation: " +
			        std::string( units, static_cast<std::size_t>( size ) ),
			      false );
		}

		extern "C" void basically_ctfe_violation_prefixed( char const *prefix,
		                                                   char const *units,
		                                                   std::int64_t size ) {
			fail( std::format(
			        "it reached a precondition violation: {}: {}",
			        prefix,
			        std::string_view( units, static_cast<std::size_t>( size ) ) ),
			      false );
		}

		/// Loads the libraries the IR can call, from the first of dirs that has
		/// each
		void load_libraries( std::vector<std::string> const &dirs ) {
			for( auto const &dir : dirs ) {
				for( auto const *extension : { ".so", ".dylib" } ) {
					auto const path = std::format( "{}/libutf8proc{}", dir, extension );
					if( llvm::sys::fs::exists( path ) ) {
						(void)llvm::sys::DynamicLibrary::LoadLibraryPermanently(
						  path.c_str( ) );
					}
				}
			}
		}

		[[noreturn]] void
		run_child( std::string const &ir, std::size_t count,
		           std::vector<std::string> const &library_dirs ) {
			llvm::InitializeNativeTarget( );
			llvm::InitializeNativeTargetAsmPrinter( );
			auto context = std::make_unique<llvm::LLVMContext>( );
			auto diagnostic = llvm::SMDiagnostic( );
			auto module = llvm::parseIR(
			  llvm::MemoryBufferRef( ir, "evaluation" ), diagnostic, *context );
			if( not module ) {
				fail( "its IR could not be read: " + diagnostic.getMessage( ).str( ) );
			}
			load_libraries( library_dirs );
			// The code runs once, so it is compiled as quickly as can be
			auto machine = llvm::orc::JITTargetMachineBuilder::detectHost( );
			if( not machine ) {
				fail( "LLVM's JIT could not start: " +
				      llvm::toString( machine.takeError( ) ) );
			}
			machine->setCodeGenOptLevel( llvm::CodeGenOptLevel::None );
			auto jit = llvm::orc::LLJITBuilder( )
			             .setJITTargetMachineBuilder( std::move( *machine ) )
			             .create( );
			if( not jit ) {
				fail( "LLVM's JIT could not start: " +
				      llvm::toString( jit.takeError( ) ) );
			}
			auto &dylib = ( *jit )->getMainJITDylib( );
			auto const prefix = ( *jit )->getDataLayout( ).getGlobalPrefix( );
			if( auto generator =
			      llvm::orc::DynamicLibrarySearchGenerator::GetForCurrentProcess(
			        prefix );
			    generator ) {
				dylib.addGenerator( std::move( *generator ) );
			}
			auto symbols = llvm::orc::SymbolMap( );
			auto add = [&]( char const *name, auto *function ) {
				symbols[( *jit )->mangleAndIntern( name )] = {
				  llvm::orc::ExecutorAddr::fromPtr(
				    reinterpret_cast<void *>( function ) ),
				  llvm::JITSymbolFlags::Exported };
			};
			add( "basically_ctfe_int", &basically_ctfe_int );
			add( "basically_ctfe_wide_int", &basically_ctfe_wide_int );
			add( "basically_ctfe_float", &basically_ctfe_float );
			add( "basically_ctfe_text", &basically_ctfe_text );
			add( "basically_ctfe_begin", &basically_ctfe_begin );
			add( "basically_ctfe_object", &basically_ctfe_object );
			add( "basically_ctfe_stop", &basically_ctfe_stop );
			add( "basically_ctfe_error", &basically_ctfe_error );
			add( "basically_ctfe_violation", &basically_ctfe_violation );
			add( "basically_ctfe_violation_prefixed",
			     &basically_ctfe_violation_prefixed );
			if( auto error = dylib.define(
			      llvm::orc::absoluteSymbols( std::move( symbols ) ) ) ) {
				fail( llvm::toString( std::move( error ) ) );
			}
			if( auto error = ( *jit )->addIRModule( llvm::orc::ThreadSafeModule(
			      std::move( module ), std::move( context ) ) ) ) {
				fail( "its IR could not be compiled: " +
				      llvm::toString( std::move( error ) ) );
			}
			// Each value, as O, its length, and it
			for( std::size_t n = 0; n < count; ++n ) {
				auto entry =
				  ( *jit )->lookup( std::format( "basically_ctfe_entry_{}", n ) );
				if( not entry ) {
					fail( llvm::toString( entry.takeError( ) ) );
				}
				result.clear( );
				entry->toPtr<void( )>( )( );
				auto const size = static_cast<std::uint64_t>( result.size( ) );
				write_all( "O" );
				write_all( std::string_view( reinterpret_cast<char const *>( &size ),
				                             sizeof( size ) ) );
				write_all( result );
			}
			::_exit( 0 );
		}
	} // namespace

	std::vector<check::evaluation>
	evaluate( check::program const &prog,
	          std::vector<ast::ASTNode const *> const &expressions,
	          std::vector<std::string> const &library_dirs,
	          std::chrono::seconds limit ) {
		auto failed = [&]( std::string why ) {
			return std::vector<check::evaluation>{
			  check::evaluation{ false, { }, std::move( why ) } };
		};
		auto options = compile_options( );
		for( auto const *expression : expressions ) {
			auto const *e =
			  dynamic_cast<ast::ASTNodeExpression const *>( expression );
			daw_fail_if( not e, "Only an expression can be worked out" );
			options.evaluate.push_back( e );
		}
		options.stack_limit = 0;
		// For this machine, where it runs
		if( not target_layout(
		      emit_options( ), options.triple, options.data_layout ) ) {
			return failed(
			  "the compiler's own machine is not one LLVM can compile for" );
		}
		auto const ir = compile( prog, options );
		if( prog.unanalysed ) {
			return { };
		}
		int fds[2];
		if( ::pipe( fds ) != 0 ) {
			return failed( "a pipe could not be made" );
		}
		auto const child = ::fork( );
		if( child < 0 ) {
			::close( fds[0] );
			::close( fds[1] );
			return failed( "a process could not be started" );
		}
		if( child == 0 ) {
			::close( fds[0] );
			result_fd = fds[1];
			run_child( ir, expressions.size( ), library_dirs );
		}
		::close( fds[1] );
		// The values as they come, each with limit to finish
		auto results = std::vector<check::evaluation>( );
		auto output = std::string( );
		auto deadline = std::chrono::steady_clock::now( ) + limit;
		bool timed_out = false;
		auto take_values = [&] {
			while( output.size( ) >= 9 and output[0] == 'O' ) {
				auto size = std::uint64_t{ };
				std::memcpy( &size, output.data( ) + 1, sizeof( size ) );
				if( output.size( ) < 9 + size ) {
					return;
				}
				results.push_back(
				  { true, output.substr( 9, static_cast<std::size_t>( size ) ), {} } );
				output.erase( 0, 9 + static_cast<std::size_t>( size ) );
				deadline = std::chrono::steady_clock::now( ) + limit;
			}
		};
		while( true ) {
			auto const left = std::chrono::duration_cast<std::chrono::milliseconds>(
			  deadline - std::chrono::steady_clock::now( ) );
			if( left.count( ) <= 0 ) {
				timed_out = true;
				break;
			}
			auto p = pollfd{ fds[0], POLLIN, 0 };
			if( ::poll( &p, 1, static_cast<int>( left.count( ) ) ) <= 0 ) {
				continue;
			}
			char buffer[4096];
			auto const n = ::read( fds[0], buffer, sizeof( buffer ) );
			if( n <= 0 ) {
				break;
			}
			output.append( buffer, static_cast<std::size_t>( n ) );
			take_values( );
		}
		::close( fds[0] );
		if( timed_out ) {
			::kill( child, SIGKILL );
		}
		int status = 0;
		::waitpid( child, &status, 0 );
		if( results.size( ) == expressions.size( ) ) {
			return results;
		}
		// Why the next did not finish
		auto why = check::evaluation{ };
		if( timed_out ) {
			why.error = std::format(
			  "it did not finish within {} second{}, the limit --const-eval-limit "
			  "sets",
			  limit.count( ),
			  limit.count( ) == 1 ? "" : "s" );
		} else if( not output.empty( ) and output[0] == 'C' ) {
			// std.compile_error's message, as it is
			why.error = "\x01" + output.substr( 1 );
		} else if( not output.empty( ) and output[0] == 'N' ) {
			why.error = output.substr( 1 );
			why.cannot = true;
		} else if( not output.empty( ) ) {
			why.error = output.substr( 1 );
		} else if( WIFSIGNALED( status ) ) {
			auto const signal = WTERMSIG( status );
			why.error = signal == SIGILL or signal == SIGTRAP
			              ? std::string( "it reached a precondition violation" )
			              : std::format( "it crashed (signal {})", signal );
		} else {
			why.error = "it ended without a value";
		}
		results.push_back( std::move( why ) );
		return results;
	}
} // namespace daw::basically::compile
