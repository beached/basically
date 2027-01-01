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

#include <llvm/ADT/SmallVector.h>
#include <llvm/Bitcode/BitcodeReader.h>
#include <llvm/Bitcode/BitcodeWriter.h>
#include <llvm/ExecutionEngine/Orc/ExecutionUtils.h>
#include <llvm/ExecutionEngine/Orc/LLJIT.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>
#include <llvm/Support/DynamicLibrary.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Support/raw_ostream.h>

#include <csignal>
#include <cstdint>
#include <cstring>
#include <format>
#include <poll.h>
#include <set>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

namespace daw::basically::compile {
	namespace {
		// The child's side: what the evaluation gives, and where it goes
		std::string result{ };
		int result_fd = -1;

		void write_all( int fd, std::string_view data ) {
			while( not data.empty( ) ) {
				auto const written = ::write( fd, data.data( ), data.size( ) );
				if( written <= 0 ) {
					return;
				}
				data.remove_prefix( static_cast<std::size_t>( written ) );
			}
		}

		void write_all( std::string_view data ) {
			write_all( result_fd, data );
		}

		bool send_all( int fd, void const *buf, std::size_t len ) {
			auto const *p = static_cast<char const *>( buf );
			while( len > 0 ) {
				auto const written = ::send( fd, p, len, MSG_NOSIGNAL );
				if( written <= 0 ) {
					return false;
				}
				p += written;
				len -= static_cast<std::size_t>( written );
			}
			return true;
		}

		bool read_exact( int fd, void *buf, std::size_t len ) {
			auto *p = static_cast<char *>( buf );
			while( len > 0 ) {
				auto const n = ::read( fd, p, len );
				if( n <= 0 ) {
					return false;
				}
				p += n;
				len -= static_cast<std::size_t>( n );
			}
			return true;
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
		/// each, once per process so forked children inherit them
		void load_libraries_once( std::vector<std::string> const &dirs ) {
			static auto loaded_dirs = std::set<std::string>( );
			for( auto const &dir : dirs ) {
				if( not loaded_dirs.insert( dir ).second ) {
					continue;
				}
				for( auto const *extension : { ".so", ".dylib" } ) {
					auto const path = std::format( "{}/libutf8proc{}", dir, extension );
					if( llvm::sys::fs::exists( path ) ) {
						(void)llvm::sys::DynamicLibrary::LoadLibraryPermanently(
						  path.c_str( ) );
					}
				}
			}
		}

		void init_jit_host_once( std::vector<std::string> const &library_dirs ) {
			static bool initialized = false;
			if( not initialized ) {
				llvm::InitializeNativeTarget( );
				llvm::InitializeNativeTargetAsmPrinter( );
				initialized = true;
			}
			load_libraries_once( library_dirs );
		}

		/// Persistent child worker: initializes LLJIT once, then evaluates each
		/// bitcode module in a fresh JITDylib so evaluations stay isolated while
		/// avoiding per-evaluation fork() and LLJIT startup overhead
		[[noreturn]] void run_worker( int sock_fd ) {
			result_fd = sock_fd;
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
			auto &main_dylib = ( *jit )->getMainJITDylib( );
			auto const prefix = ( *jit )->getDataLayout( ).getGlobalPrefix( );
			if( auto generator =
			      llvm::orc::DynamicLibrarySearchGenerator::GetForCurrentProcess(
			        prefix );
			    generator ) {
				main_dylib.addGenerator( std::move( *generator ) );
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
			if( auto error = main_dylib.define(
			      llvm::orc::absoluteSymbols( std::move( symbols ) ) ) ) {
				fail( llvm::toString( std::move( error ) ) );
			}

			auto bc_buf = std::string( );
			for( std::uint64_t eval_id = 0;; ++eval_id ) {
				std::uint64_t header[2] = { 0, 0 };
				if( not read_exact( sock_fd, header, sizeof( header ) ) ) {
					::_exit( 0 );
				}
				auto const count = static_cast<std::size_t>( header[0] );
				auto const bc_size = static_cast<std::size_t>( header[1] );
				bc_buf.resize( bc_size );
				if( bc_size > 0 and
				    not read_exact( sock_fd, bc_buf.data( ), bc_size ) ) {
					::_exit( 0 );
				}
				auto context = std::make_unique<llvm::LLVMContext>( );
				auto module = llvm::parseBitcodeFile(
				  llvm::MemoryBufferRef( bc_buf, "evaluation" ), *context );
				if( not module ) {
					fail( "its IR could not be read: " +
					      llvm::toString( module.takeError( ) ) );
				}
				auto dylib =
				  ( *jit )->createJITDylib( std::format( "eval_{}", eval_id ) );
				if( not dylib ) {
					fail( "LLVM's JIT could not start: " +
					      llvm::toString( dylib.takeError( ) ) );
				}
				dylib->addToLinkOrder( main_dylib );
				if( auto error = ( *jit )->addIRModule(
				      *dylib,
				      llvm::orc::ThreadSafeModule( std::move( *module ),
							                             std::move( context ) ) ) ) {
					fail( "its IR could not be compiled: " +
					      llvm::toString( std::move( error ) ) );
				}
				// Each value, as O, its length, and it
				for( std::size_t n = 0; n < count; ++n ) {
					auto entry = ( *jit )->lookup(
					  *dylib, std::format( "basically_ctfe_entry_{}", n ) );
					if( not entry ) {
						fail( llvm::toString( entry.takeError( ) ) );
					}
					result.clear( );
					entry->toPtr<void( )>( )( );
					auto const size = static_cast<std::uint64_t>( result.size( ) );
					auto frame = std::string( );
					frame.reserve( 9 + result.size( ) );
					frame.push_back( 'O' );
					frame.append( reinterpret_cast<char const *>( &size ),
					              sizeof( size ) );
					frame.append( result );
					write_all( frame );
				}
				if( auto error =
				      ( *jit )->getExecutionSession( ).removeJITDylib( *dylib ) ) {
					llvm::consumeError( std::move( error ) );
				}
			}
		}

		struct ctfe_worker {
			pid_t pid = -1;
			int sock = -1;

			~ctfe_worker( ) {
				stop( false );
			}

			int stop( bool force_kill ) {
				int status = 0;
				if( sock >= 0 ) {
					::close( sock );
					sock = -1;
				}
				if( pid > 0 ) {
					if( force_kill ) {
						::kill( pid, SIGKILL );
					}
					::waitpid( pid, &status, 0 );
					pid = -1;
				}
				return status;
			}

			bool ensure_started( std::vector<std::string> const &library_dirs ) {
				if( pid > 0 and sock >= 0 ) {
					return true;
				}
				init_jit_host_once( library_dirs );
				int sv[2];
				if( ::socketpair( AF_UNIX, SOCK_STREAM, 0, sv ) != 0 ) {
					return false;
				}
				auto const child = ::fork( );
				if( child < 0 ) {
					::close( sv[0] );
					::close( sv[1] );
					return false;
				}
				if( child == 0 ) {
					::close( sv[0] );
					run_worker( sv[1] );
				}
				::close( sv[1] );
				pid = child;
				sock = sv[0];
				return true;
			}
		};

		ctfe_worker &persistent_worker( ) {
			static auto worker = ctfe_worker( );
			return worker;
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
		// For this machine, where it runs (cached once per process)
		static auto const host_layout = [&] {
			auto triple = std::string( );
			auto layout = std::string( );
			bool const ok = target_layout( emit_options( ), triple, layout );
			return std::tuple{ ok, std::move( triple ), std::move( layout ) };
		}( );
		if( not std::get<0>( host_layout ) ) {
			return failed(
			  "the compiler's own machine is not one LLVM can compile for" );
		}
		options.triple = std::get<1>( host_layout );
		options.data_layout = std::get<2>( host_layout );
		auto mod = compile_module( prog, options );
		if( prog.unanalysed ) {
			return { };
		}
		auto bc = llvm::SmallVector<char, 0>( );
		{
			auto os = llvm::raw_svector_ostream( bc );
			llvm::WriteBitcodeToFile( *mod.module, os );
		}
		auto &worker = persistent_worker( );
		if( not worker.ensure_started( library_dirs ) ) {
			return failed( "a process could not be started" );
		}
		std::uint64_t const header[2] = {
		  static_cast<std::uint64_t>( expressions.size( ) ),
		  static_cast<std::uint64_t>( bc.size( ) ) };
		if( not send_all( worker.sock, header, sizeof( header ) ) or
		    ( not bc.empty( ) and
		      not send_all( worker.sock, bc.data( ), bc.size( ) ) ) ) {
			(void)worker.stop( true );
			return failed( "could not send evaluation to worker" );
		}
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
		while( results.size( ) < expressions.size( ) ) {
			auto const left = std::chrono::duration_cast<std::chrono::milliseconds>(
			  deadline - std::chrono::steady_clock::now( ) );
			if( left.count( ) <= 0 ) {
				timed_out = true;
				break;
			}
			auto p = pollfd{ worker.sock, POLLIN, 0 };
			if( ::poll( &p, 1, static_cast<int>( left.count( ) ) ) <= 0 ) {
				continue;
			}
			char buffer[4096];
			auto const n = ::read( worker.sock, buffer, sizeof( buffer ) );
			if( n <= 0 ) {
				break;
			}
			output.append( buffer, static_cast<std::size_t>( n ) );
			take_values( );
		}
		if( results.size( ) == expressions.size( ) ) {
			return results;
		}
		// An error, crash, or timeout ends the worker so the next evaluation
		// starts cleanly
		int const status = worker.stop( timed_out );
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
