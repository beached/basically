// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/compile/emit.h"
#include "daw/basically/compile.h"
#include "daw/basically/compile/install.h"

#include <llvm/ADT/StringExtras.h>
#include <llvm/Config/llvm-config.h>
#include <llvm/IR/DebugInfoMetadata.h>
#include <llvm/IR/DiagnosticHandler.h>
#include <llvm/IR/DiagnosticInfo.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/LegacyPassManager.h>
#include <llvm/IR/Metadata.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Verifier.h>
#include <llvm/IRReader/IRReader.h>
#include <llvm/MC/MCAsmInfo.h>
#include <llvm/MC/MCSubtargetInfo.h>
#include <llvm/MC/TargetRegistry.h>
#include <llvm/ObjCopy/ConfigManager.h>
#include <llvm/ObjCopy/ObjCopy.h>
#include <llvm/Object/Binary.h>
#include <llvm/Passes/PassBuilder.h>
#include <llvm/Support/CRC.h>
#include <llvm/Support/CommandLine.h>
#include <llvm/Support/ErrorHandling.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/Path.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/SourceMgr.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Support/raw_ostream.h>
#include <llvm/Target/TargetMachine.h>
#include <llvm/Target/TargetOptions.h>
#include <llvm/TargetParser/Host.h>
#include <llvm/TargetParser/Triple.h>
#include <llvm/Transforms/IPO/GlobalDCE.h>
#include <llvm/Transforms/Instrumentation/AddressSanitizer.h>
#include <llvm/Transforms/Instrumentation/ThreadSanitizer.h>
#include <set>

#include <cctype>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace daw::basically::compile {
	namespace {
		bool fail( std::string const &message ) {
			std::cerr << "basically: error: " << message << '\n';
			return false;
		}

		[[nodiscard]] llvm::OptimizationLevel pass_level( OptimizeLevel level ) {
			switch( level ) {
			case OptimizeLevel::O0:
				return llvm::OptimizationLevel::O0;
			case OptimizeLevel::O1:
				return llvm::OptimizationLevel::O1;
			case OptimizeLevel::O2:
				return llvm::OptimizationLevel::O2;
			case OptimizeLevel::O3:
				return llvm::OptimizationLevel::O3;
			case OptimizeLevel::Os:
				return llvm::OptimizationLevel::Os;
			case OptimizeLevel::Oz:
				return llvm::OptimizationLevel::Oz;
			}
			return llvm::OptimizationLevel::O0;
		}

		[[nodiscard]] llvm::CodeGenOptLevel codegen_level( OptimizeLevel level ) {
			switch( level ) {
			case OptimizeLevel::O0:
				return llvm::CodeGenOptLevel::None;
			case OptimizeLevel::O1:
				return llvm::CodeGenOptLevel::Less;
			case OptimizeLevel::O2:
			case OptimizeLevel::Os:
			case OptimizeLevel::Oz:
				return llvm::CodeGenOptLevel::Default;
			case OptimizeLevel::O3:
				return llvm::CodeGenOptLevel::Aggressive;
			}
			return llvm::CodeGenOptLevel::None;
		}

		/// The CPU and features to generate code for
		[[nodiscard]] std::pair<std::string, std::string>
		cpu_and_features( emit_options const &options ) {
			auto const host = llvm::sys::getHostCPUName( );
			// The default is this machine's CPU, when the code is for it and LLVM
			// knows what the CPU is
			bool const native = options.cpu == "native" or
			                    ( options.cpu.empty( ) and options.target.empty( ) and
			                      host != "generic" and not host.empty( ) );
			if( not native ) {
				return { options.cpu, options.features };
			}
			auto features = std::string( );
			for( auto const &feature : llvm::sys::getHostCPUFeatures( ) ) {
				if( not features.empty( ) ) {
					features += ',';
				}
				features += ( feature.second ? "+" : "-" ) + feature.first( ).str( );
			}
			// Features given after native change it
			if( not options.features.empty( ) ) {
				if( not features.empty( ) ) {
					features += ',';
				}
				features += options.features;
			}
			return { host.str( ), features };
		}

		/// Optimizes the module, then tells options.on_certain_violation when it
		/// always stops at a violation or an uncaught error
		void optimize( llvm::Module &module, llvm::TargetMachine &machine,
		               emit_options const &options ) {
			auto const level = options.optimize;
			auto loops = llvm::LoopAnalysisManager( );
			auto functions = llvm::FunctionAnalysisManager( );
			auto cgscc = llvm::CGSCCAnalysisManager( );
			auto modules = llvm::ModuleAnalysisManager( );
			auto builder = llvm::PassBuilder( &machine );
			builder.registerModuleAnalyses( modules );
			builder.registerCGSCCAnalyses( cgscc );
			builder.registerFunctionAnalyses( functions );
			builder.registerLoopAnalyses( loops );
			builder.crossRegisterProxies( loops, functions, cgscc, modules );
			// Before optimizing, so that inlining keeps what is checked together
			if( options.sanitize != Sanitizer::None ) {
				auto const attribute = options.sanitize == Sanitizer::Address
				                         ? llvm::Attribute::SanitizeAddress
				                         : llvm::Attribute::SanitizeThread;
				for( auto &fn : module ) {
					if( not fn.isDeclaration( ) ) {
						fn.addFnAttr( attribute );
					}
				}
			}
			auto const pass = pass_level( level );
			auto pipeline = level == OptimizeLevel::O0
			                  ? builder.buildO0DefaultPipeline( pass )
			                  : builder.buildPerModuleDefaultPipeline( pass );
			pipeline.run( module, modules );
			if( options.on_certain_violation ) {
				if( auto const found = find_certain_violation( module, functions );
				    found ) {
					options.on_certain_violation( *found );
				}
			}
			if( remove_markers( module ) ) {
				// The texts they had
				modules.clear( );
				auto unused = llvm::ModulePassManager( );
				unused.addPass( llvm::GlobalDCEPass( ) );
				unused.run( module, modules );
			}
			// Last, so that what looks for certain violations does not see it
			if( options.sanitize != Sanitizer::None ) {
				modules.clear( );
				auto instrument = llvm::ModulePassManager( );
				switch( options.sanitize ) {
				case Sanitizer::Address:
					instrument.addPass(
					  llvm::AddressSanitizerPass( llvm::AddressSanitizerOptions( ) ) );
					break;
				case Sanitizer::Thread:
					instrument.addPass( llvm::ModuleThreadSanitizerPass( ) );
					instrument.addPass( llvm::createModuleToFunctionPassAdaptor(
					  llvm::ThreadSanitizerPass( ) ) );
					break;
				case Sanitizer::None:
					break;
				}
				instrument.run( module, modules );
			}
		}

		class spill_diagnostic_handler final : public llvm::DiagnosticHandler {
			WarnSpills mode;
			std::function<void( register_spill const & )> const &callback;

			static std::uint64_t parse_u64( llvm::StringRef text ) {
				auto value = std::uint64_t{ 0 };
				(void)text.getAsInteger( 10, value );
				return value;
			}

		public:
			spill_diagnostic_handler(
			  WarnSpills m, std::function<void( register_spill const & )> const &cb )
			  : mode( m )
			  , callback( cb ) {}

			bool
			isMissedOptRemarkEnabled( llvm::StringRef pass_name ) const override {
				return pass_name == "regalloc";
			}

			bool isAnyRemarkEnabled( ) const override {
				return true;
			}

			bool handleDiagnostics( llvm::DiagnosticInfo const &di ) override {
				auto const *remark =
				  llvm::dyn_cast<llvm::DiagnosticInfoOptimizationBase>( &di );
				if( not remark or not remark->isMissed( ) or
				    remark->getPassName( ) != "regalloc" ) {
					return false;
				}
				auto const name = remark->getRemarkName( );
				bool const in_loop = name == "LoopSpillReloadCopies";
				bool const in_func = name == "SpillReloadCopies";
				if( not in_loop and not in_func ) {
					return true;
				}
				if( mode == WarnSpills::Loops and not in_loop ) {
					return true;
				}
				auto spill = register_spill( );
				spill.in_loop = in_loop;
				for( auto const &arg : remark->getArgs( ) ) {
					if( arg.Key == "NumSpills" ) {
						spill.spills = parse_u64( arg.Val );
					} else if( arg.Key == "NumReloads" ) {
						spill.reloads = parse_u64( arg.Val );
					} else if( arg.Key == "NumFoldedSpills" ) {
						spill.folded_spills = parse_u64( arg.Val );
					} else if( arg.Key == "NumFoldedReloads" ) {
						spill.folded_reloads = parse_u64( arg.Val );
					}
				}
				if( spill.spills == 0 and spill.reloads == 0 and
				    spill.folded_spills == 0 and spill.folded_reloads == 0 ) {
					return true;
				}
				if( auto const loc = remark->getLocation( ); loc.isValid( ) ) {
					spill.path = loc.getAbsolutePath( );
					spill.line = loc.getLine( );
				}
				auto const &fn = remark->getFunction( );
				if( auto const *sp = fn.getSubprogram( ); sp ) {
					spill.function_name = sp->getName( ).str( );
					spill.function_line = sp->getLine( );
					auto const fn_loc = llvm::DiagnosticLocation( sp );
					if( fn_loc.isValid( ) ) {
						spill.function_path = fn_loc.getAbsolutePath( );
					}
				} else {
					spill.function_name = fn.getName( ).str( );
				}
				if( callback ) {
					callback( spill );
				}
				return true;
			}
		};

		/// Writes the module as an object file or assembly to path
		[[nodiscard]] bool write_code( llvm::Module &module,
		                               llvm::TargetMachine &machine,
		                               llvm::CodeGenFileType type,
		                               std::string const &path ) {
			auto error = std::error_code( );
			auto out = llvm::raw_fd_ostream( path, error, llvm::sys::fs::OF_None );
			if( error ) {
				return fail( "cannot write " + path + ": " + error.message( ) );
			}
			auto passes = llvm::legacy::PassManager( );
			if( machine.addPassesToEmitFile( passes, out, nullptr, type ) ) {
				return fail( "the target cannot write this kind of file" );
			}
			passes.run( module );
			out.flush( );
			return not out.has_error( ) or fail( "cannot write " + path );
		}

		/// The lines of each source file the assembly names, read when first
		/// needed.  A file that cannot be read has no lines
		class source_lines {
			std::map<std::string, std::vector<std::string>> files{ };

		public:
			[[nodiscard]] std::string const *line( std::string const &path,
			                                       unsigned number ) {
				auto it = files.find( path );
				if( it == files.end( ) ) {
					auto lines = std::vector<std::string>( );
					if( auto buffer = llvm::MemoryBuffer::getFile( path ); buffer ) {
						auto text = ( *buffer )->getBuffer( );
						while( not text.empty( ) ) {
							auto const [first, rest] = text.split( '\n' );
							lines.emplace_back( first.rtrim( "\r" ) );
							text = rest;
						}
					}
					it = files.emplace( path, std::move( lines ) ).first;
				}
				if( number == 0 or number > it->second.size( ) ) {
					return nullptr;
				}
				return &it->second[number - 1];
			}
		};

		/// The quoted strings of an assembler directive, in order
		[[nodiscard]] std::vector<std::string> quoted( llvm::StringRef text ) {
			auto result = std::vector<std::string>( );
			while( true ) {
				auto const open = text.find( '"' );
				if( open == llvm::StringRef::npos ) {
					return result;
				}
				auto const close = text.find( '"', open + 1 );
				if( close == llvm::StringRef::npos ) {
					return result;
				}
				result.emplace_back( text.slice( open + 1, close ) );
				text = text.drop_front( close + 1 );
			}
		}

		/// Puts each source line, as a comment, before the instructions made
		/// for it: where a .loc directive names a different line than the one
		/// before.  Assembly without debug info has no .loc directives, so is
		/// unchanged
		[[nodiscard]] std::string with_source( llvm::StringRef assembly,
		                                       llvm::StringRef comment ) {
			auto sources = source_lines( );
			auto files = std::map<unsigned, std::string>( );
			auto result = std::string( );
			result.reserve( assembly.size( ) * 2 );
			auto shown_file = 0U;
			auto shown_line = 0U;
			while( not assembly.empty( ) ) {
				auto const [line, rest] = assembly.split( '\n' );
				assembly = rest;
				auto code = line.ltrim( );
				if( not line.empty( ) and line == code and
				    code.split( comment ).first.rtrim( ).ends_with( ":" ) ) {
					// A label: a jump can arrive here, so the line is shown again
					shown_line = 0;
				}
				if( code.consume_front( ".file" ) and not code.empty( ) and
				    std::isspace( static_cast<unsigned char>( code.front( ) ) ) ) {
					// .file N "directory" "name", or .file N "path"
					auto number = 0U;
					auto fields = code.ltrim( );
					if( not fields.consumeInteger( 10, number ) ) {
						auto const names = quoted( fields );
						if( names.size( ) >= 2 ) {
							files[number] = names[0] + "/" + names[1];
						} else if( names.size( ) == 1 ) {
							files[number] = names[0];
						}
					}
				} else if( auto loc = line.ltrim( ); loc.consume_front( ".loc" ) ) {
					// .loc N line column ...
					auto file = 0U;
					auto number = 0U;
					loc = loc.ltrim( );
					if( not loc.consumeInteger( 10, file ) ) {
						loc = loc.ltrim( );
						if( not loc.consumeInteger( 10, number ) and number != 0 and
						    ( file != shown_file or number != shown_line ) ) {
							if( auto const it = files.find( file ); it != files.end( ) ) {
								if( auto const *text = sources.line( it->second, number );
								    text ) {
									auto const name = llvm::sys::path::filename( it->second );
									result += '\t';
									result += comment;
									result += ' ';
									result += name;
									result += ':';
									result += std::to_string( number );
									result += ": ";
									result += llvm::StringRef( *text ).trim( );
									result += '\n';
									shown_file = file;
									shown_line = number;
								}
							}
						}
					}
				}
				result += line;
				result += '\n';
			}
			return result;
		}

		/// Writes the module as assembly to path, with the source lines as
		/// comments
		[[nodiscard]] bool write_assembly( llvm::Module &module,
		                                   llvm::TargetMachine &machine,
		                                   std::string const &path ) {
			auto assembly = llvm::SmallString<0>( );
			{
				auto buffer = llvm::raw_svector_ostream( assembly );
				auto passes = llvm::legacy::PassManager( );
				if( machine.addPassesToEmitFile(
				      passes, buffer, nullptr, llvm::CodeGenFileType::AssemblyFile ) ) {
					return fail( "the target cannot write this kind of file" );
				}
				passes.run( module );
			}
			auto error = std::error_code( );
			auto out = llvm::raw_fd_ostream( path, error, llvm::sys::fs::OF_Text );
			if( error ) {
				return fail( "cannot write " + path + ": " + error.message( ) );
			}
			out << with_source( assembly.str( ),
			                    machine.getMCAsmInfo( )->getCommentString( ) );
			out.flush( );
			return not out.has_error( ) or fail( "cannot write " + path );
		}

		/// Moves the debug information of an ELF program to program.debug, and
		/// leaves a link to it in the program, with the CRC of the file.  gdb
		/// and lldb look for the file next to the program
		[[nodiscard]] bool split_elf( std::string const &program ) {
			auto const debug_path = program + ".debug";
			auto status = llvm::sys::fs::file_status( );
			if( auto ec = llvm::sys::fs::status( program, status ); ec ) {
				return fail( "cannot read " + program + ": " + ec.message( ) );
			}
			auto const stripped = program + ".stripped";
			{
				auto input = llvm::object::createBinary( program );
				if( not input ) {
					return fail( "cannot read " + program + ": " +
					             llvm::toString( input.takeError( ) ) );
				}
				auto copy = [&]( llvm::objcopy::ConfigManager const &config,
				                 std::string const &path ) {
					auto error = std::error_code( );
					auto out =
					  llvm::raw_fd_ostream( path, error, llvm::sys::fs::OF_None );
					if( error ) {
						return fail( "cannot write " + path + ": " + error.message( ) );
					}
					if( auto e = llvm::objcopy::executeObjcopyOnBinary(
					      config, *input->getBinary( ), out ) ) {
						return fail( "cannot split the debug information: " +
						             llvm::toString( std::move( e ) ) );
					}
					out.close( );
					return not out.has_error( ) or fail( "cannot write " + path );
				};
				auto keep = llvm::objcopy::ConfigManager( );
				keep.Common.OnlyKeepDebug = true;
				if( not copy( keep, debug_path ) ) {
					return false;
				}
				auto debug_file = llvm::MemoryBuffer::getFile( debug_path );
				if( not debug_file ) {
					return fail( "cannot read " + debug_path );
				}
				auto const name =
				  std::string( llvm::sys::path::filename( debug_path ) );
				auto strip = llvm::objcopy::ConfigManager( );
				strip.Common.StripDebug = true;
				strip.Common.AddGnuDebugLink = name;
				strip.Common.GnuDebugLinkCRC32 = llvm::crc32(
				  llvm::arrayRefFromStringRef( ( *debug_file )->getBuffer( ) ) );
				if( not copy( strip, stripped ) ) {
					return false;
				}
			}
			// Still a program that can run
			(void)llvm::sys::fs::setPermissions( stripped, status.permissions( ) );
			if( auto ec = llvm::sys::fs::rename( stripped, program ); ec ) {
				return fail( "cannot write " + program + ": " + ec.message( ) );
			}
			return true;
		}

		/// Puts the debug information of a macOS program in program.dSYM, as
		/// clang does.  It is left in the object files, which are removed
		[[nodiscard]] bool make_dsym( std::string const &program ) {
			auto dsymutil = llvm::sys::findProgramByName( "dsymutil" );
			if( not dsymutil ) {
				return fail( "cannot find dsymutil, which makes program.dSYM" );
			}
			auto const args = std::vector<llvm::StringRef>{ "dsymutil", program };
			auto message = std::string( );
			if( llvm::sys::ExecuteAndWait(
			      *dsymutil, args, std::nullopt, { }, 0, 0, &message ) != 0 ) {
				return fail( "dsymutil failed" +
				             ( message.empty( ) ? std::string( ) : ": " + message ) );
			}
			return true;
		}

		/// Takes the names of the libraries a program uses out of its module.  An
		/// object file that is linked here does not need to name them, and lld
		/// would look for the ones that are linked statically
		[[nodiscard]] std::vector<std::string>
		take_libraries( llvm::Module &module ) {
			auto result = std::vector<std::string>( );
			if( auto *libraries =
			      module.getNamedMetadata( "llvm.dependent-libraries" ) ) {
				for( auto const *node : libraries->operands( ) ) {
					result.push_back( llvm::cast<llvm::MDString>( node->getOperand( 0 ) )
					                    ->getString( )
					                    .str( ) );
				}
				module.eraseNamedMetadata( libraries );
			}
			return result;
		}

		/// Links the object file into an executable or shared library with the
		/// linker
		[[nodiscard]] bool link( llvm::Triple const &triple,
		                         std::vector<std::string> const &libraries,
		                         std::string const &object,
		                         emit_options const &options ) {
			auto name = options.linker;
			if( name.empty( ) ) {
				name = "cc";
				if( options.sanitize != Sanitizer::None ) {
					// The clang of this LLVM, if there is one
					name = "clang-" + std::to_string( LLVM_VERSION_MAJOR );
					if( not llvm::sys::findProgramByName( name ) ) {
						name = "clang";
					}
				}
			}
			auto linker = llvm::sys::findProgramByName( name );
			if( not linker ) {
				return fail( "cannot find the linker " + name );
			}
			auto args = std::vector<std::string>{ name };
			if( options.sanitize == Sanitizer::Address ) {
				args.push_back( "-fsanitize=address" );
			} else if( options.sanitize == Sanitizer::Thread ) {
				args.push_back( "-fsanitize=thread" );
			}
			if( options.kind == OutputKind::SharedLibrary ) {
				args.push_back( triple.isOSDarwin( ) ? "-dynamiclib" : "-shared" );
			}
			args.push_back( object );
			args.push_back( "-o" );
			args.push_back( options.output );
			auto dirs = options.library_dirs;
			if( options.shared_runtime ) {
				for( auto const &dir : installed_files( ).shared_dirs ) {
					dirs.push_back( dir );
				}
			} else if( triple.isOSBinFormatELF( ) ) {
				// Leaves out what the program does not use of the static libraries
				args.push_back( "-Wl,--gc-sections" );
				if( options.kind == OutputKind::SharedLibrary ) {
					// Keep symbols from statically linked archives hidden inside the .so
					args.push_back( "-Wl,--exclude-libs,ALL" );
				}
			}
			for( auto const &dir : dirs ) {
				args.push_back( "-L" + dir );
				// So that the program finds the libraries when it runs
				args.push_back( "-Wl,-rpath," + dir );
			}
			// Before the libraries, so that one such as -Wl,--as-needed applies to
			// them
			args.insert(
			  args.end( ), options.linker_args.begin( ), options.linker_args.end( ) );
			for( auto const &library : libraries ) {
				if( not options.shared_runtime and library == "utf8proc" ) {
					args.push_back( installed_files( ).static_utf8proc );
				} else {
					args.push_back( "-l" + library );
				}
			}
			// The code generator can call C's math library, e.g. roundf for a
			// vector of floats on a CPU without an instruction for it
			args.push_back( "-lm" );
			auto refs = std::vector<llvm::StringRef>( args.begin( ), args.end( ) );
			auto message = std::string( );
			auto result = llvm::sys::ExecuteAndWait(
			  *linker, refs, std::nullopt, { }, 0, 0, &message );
			if( result != 0 ) {
				return fail( "linking failed" +
				             ( message.empty( ) ? std::string( ) : ": " + message ) );
			}
			return true;
		}

		/// Archives the object file into a static library (.a) with llvm-ar or ar
		[[nodiscard]] bool archive_static( std::string const &object,
		                                   std::string const &output ) {
			auto archiver = llvm::sys::findProgramByName( "llvm-ar" );
			if( not archiver ) {
				archiver = llvm::sys::findProgramByName( "ar" );
			}
			if( not archiver ) {
				return fail( "cannot find llvm-ar or ar to build a static library" );
			}
			(void)llvm::sys::fs::remove( output );
			auto const args =
			  std::vector<llvm::StringRef>{ *archiver, "rcs", output, object };
			auto message = std::string( );
			if( llvm::sys::ExecuteAndWait(
			      *archiver, args, std::nullopt, { }, 0, 0, &message ) != 0 ) {
				return fail( "archiving failed" +
				             ( message.empty( ) ? std::string( ) : ": " + message ) );
			}
			return true;
		}
	} // namespace

	namespace {
		/// Has LLVM write x86 assembly in the syntax asked for.  As with clang, it
		/// is LLVM's own option that does it, which also writes the .intel_syntax
		/// directive that assemblers need.  The templates of ASM statements are
		/// still read as AT&T, and written in the syntax asked for
		[[nodiscard]] bool set_asm_syntax( AsmSyntax syntax,
		                                   llvm::Triple const &triple ) {
			switch( syntax ) {
			case AsmSyntax::ATT:
				return true;
			case AsmSyntax::Intel:
				break;
			}
			if( not triple.isX86( ) ) {
				return fail( "-fasm=intel is only for x86, not " + triple.str( ) );
			}
			// LLVM takes an option once, and a machine is made more than once
			static bool const is_set = [] {
				char const *const args[] = { "basically", "-x86-asm-syntax=intel" };
				return llvm::cl::ParseCommandLineOptions( 2, args, "", &llvm::errs( ) );
			}( );
			return is_set or fail( "LLVM cannot write Intel syntax" );
		}

		/// The target machine options ask for, or null after writing why there is
		/// none
		[[nodiscard]] std::unique_ptr<llvm::TargetMachine>
		make_machine( emit_options const &options, llvm::Triple &triple ) {
			llvm::InitializeAllTargetInfos( );
			llvm::InitializeAllTargets( );
			llvm::InitializeAllTargetMCs( );
			llvm::InitializeAllAsmPrinters( );
			llvm::InitializeAllAsmParsers( );
			triple = llvm::Triple( options.target.empty( )
			                         ? llvm::sys::getDefaultTargetTriple( )
			                         : llvm::Triple::normalize( options.target ) );
			auto error = std::string( );
			auto const *target = llvm::TargetRegistry::lookupTarget( triple, error );
			if( not target ) {
				(void)fail( error );
				return nullptr;
			}
			if( not set_asm_syntax( options.asm_syntax, triple ) ) {
				return nullptr;
			}
			auto const [cpu, features] = cpu_and_features( options );
			auto target_options = llvm::TargetOptions( );
			target_options.MCOptions.AsmVerbose = options.verbose_asm;
			if( options.optimize != OptimizeLevel::O0 ) {
				target_options.EnableIPRA = true;
			}
			auto machine = std::unique_ptr<llvm::TargetMachine>(
			  target->createTargetMachine( triple,
			                               cpu,
			                               features,
			                               target_options,
			                               llvm::Reloc::PIC_,
			                               std::nullopt,
			                               codegen_level( options.optimize ) ) );
			if( not machine ) {
				(void)fail( "cannot generate code for " + triple.str( ) );
			}
			return machine;
		}
	} // namespace

	void target_names( std::string const &triple, std::string &arch,
	                   std::string &os ) {
		auto const t = llvm::Triple( triple );
		arch = llvm::Triple::getArchTypeName( t.getArch( ) ).str( );
		// Apple's names its systems darwin and macosx; macos is what people say
		if( t.isMacOSX( ) ) {
			os = "macos";
		} else {
			os = llvm::Triple::getOSTypeName( t.getOS( ) ).str( );
		}
	}

	std::function<std::optional<bool>( std::string const & )>
	feature_test( emit_options const &options ) {
		auto triple = llvm::Triple( );
		auto machine =
		  std::shared_ptr<llvm::TargetMachine>( make_machine( options, triple ) );
		// The features of the common targets' CPUs, so that a feature of another
		// target is FALSE, and a misspelled one an error
		auto known = std::make_shared<std::set<std::string>>( );
		for( auto const *name : { "x86_64-linux-gnu",
		                          "aarch64-linux-gnu",
		                          "arm-linux-gnueabihf",
		                          "riscv64-linux-gnu",
		                          "powerpc64le-linux-gnu",
		                          "wasm32-unknown-unknown",
		                          "loongarch64-linux-gnu",
		                          "s390x-linux-gnu",
		                          "mips64-linux-gnuabi64" } ) {
			auto error = std::string( );
			auto const other = llvm::Triple( name );
			if( auto const *target =
			      llvm::TargetRegistry::lookupTarget( other, error );
			    target ) {
#if LLVM_VERSION_MAJOR >= 22
				auto info = std::unique_ptr<llvm::MCSubtargetInfo>(
				  target->createMCSubtargetInfo( other, "", "" ) );
#else
				auto info = std::unique_ptr<llvm::MCSubtargetInfo>(
				  target->createMCSubtargetInfo( other.str( ), "", "" ) );
#endif
				if( info ) {
					for( auto const &kv : info->getAllProcessorFeatures( ) ) {
						known->insert( kv.Key );
					}
				}
			}
		}
		return
		  [machine, known]( std::string const &feature ) -> std::optional<bool> {
			  if( not machine ) {
				  return std::nullopt;
			  }
			  auto const *info = machine->getMCSubtargetInfo( );
			  bool here = false;
			  for( auto const &kv : info->getAllProcessorFeatures( ) ) {
				  here = here or feature == kv.Key;
			  }
			  if( not here ) {
				  return known->contains( feature ) ? std::optional<bool>( false )
				                                    : std::nullopt;
			  }
			  return info->checkFeatures( "+" + feature );
		  };
	}

	bool target_layout( emit_options const &options, std::string &triple,
	                    std::string &data_layout ) {
		auto target_triple = llvm::Triple( );
		auto const machine = make_machine( options, target_triple );
		if( not machine ) {
			return false;
		}
		triple = target_triple.str( );
		data_layout = machine->createDataLayout( ).getStringRepresentation( );
		return true;
	}

	namespace {
		bool emit_module( llvm::LLVMContext &ctx,
		                  std::unique_ptr<llvm::Module> module,
		                  emit_options const &options ) {
			// An intrinsic the CPU has no instruction for cannot be compiled, and
			// LLVM stops then.  Say why, instead of crashing
			llvm::install_fatal_error_handler(
			  []( void *, char const *reason, bool ) {
				  auto why = llvm::StringRef( reason ).rtrim( " \n!." );
				  llvm::errs( )
				    << "basically: error: LLVM cannot generate code: " << why
				    << ".  If an intrinsic needs a CPU feature, std.target.has "
				       "tells whether the CPU "
				       "being compiled for has it\n";
				  std::exit( 1 );
			  } );
			auto triple = llvm::Triple( );
			auto machine = make_machine( options, triple );
			if( not machine ) {
				return false;
			}
			auto const [cpu, features] = cpu_and_features( options );
			module->setTargetTriple( triple );
			module->setDataLayout( machine->createDataLayout( ) );
			// Nothing unwinds: a THROW returns normally with the error in a slot, and
		// C functions, including LIB ones and the runtime library's, do not throw.
		// A foreign exception that reaches Basically code then stops the program,
		// as it would skip destructors.  Functions defined here keep unwind tables,
		// as clang's do, for debuggers, profilers and stack traces
		// Windows always probes, its own way.  LLVM only knows how to probe in
		// line for these targets, and takes the name as a function to call on
		// others
		bool const stack_probes =
		  options.stack_probes and not triple.isOSWindows( ) and
		  ( triple.isX86( ) or triple.isAArch64( ) or triple.isRISCV( ) );
		// WebAssembly's return addresses are not in memory the program can write
		bool const stack_protector =
		  options.stack_protector and not triple.isWasm( );
		bool const preserve_most_ok =
		  ( triple.isX86( ) and triple.isArch64Bit( ) ) or triple.isAArch64( );
		auto direct_calls_only = []( llvm::Function const &fn ) {
			for( auto const &use : fn.uses( ) ) {
				auto const *call = llvm::dyn_cast<llvm::CallBase>( use.getUser( ) );
				if( not call or not call->isCallee( &use ) ) {
					return false;
				}
			}
			return true;
		};
		// Collect functions connected by musttail calls so caller and callee
		// always share the same calling convention (required by LLVM verifier).
		auto musttail_adj =
		  std::map<llvm::Function *, std::vector<llvm::Function *>>( );
		for( auto &f : *module ) {
			if( f.isDeclaration( ) ) {
				continue;
			}
			for( auto &bb : f ) {
				for( auto &inst : bb ) {
					if( auto *ci = llvm::dyn_cast<llvm::CallInst>( &inst );
					    ci and ci->isMustTailCall( ) ) {
						if( auto *callee = ci->getCalledFunction( ); callee ) {
							musttail_adj[&f].push_back( callee );
							musttail_adj[callee].push_back( &f );
						}
					}
				}
			}
		}
		auto musttail_force_c = std::set<llvm::Function *>( );
		auto musttail_visited = std::set<llvm::Function *>( );
		for( auto const &[start, _] : musttail_adj ) {
			if( musttail_visited.contains( start ) ) {
				continue;
			}
			auto component = std::vector<llvm::Function *>{ start };
			musttail_visited.insert( start );
			bool needs_c = false;
			for( std::size_t idx = 0; idx < component.size( ); ++idx ) {
				auto *cur = component[idx];
				if( cur->isDeclaration( ) or not cur->hasLocalLinkage( ) or
				    not direct_calls_only( *cur ) ) {
					needs_c = true;
				}
				for( auto *next : musttail_adj[cur] ) {
					if( musttail_visited.insert( next ).second ) {
						component.push_back( next );
					}
				}
			}
			if( needs_c ) {
				for( auto *cur : component ) {
					musttail_force_c.insert( cur );
				}
			}
		}
		for( auto &f : *module ) {
			if( f.isIntrinsic( ) ) {
				continue;
			}
			f.addFnAttr( llvm::Attribute::NoUnwind );
			if( f.isDeclaration( ) ) {
				continue;
			}
			f.setUWTableKind( llvm::UWTableKind::Async );
			if( stack_probes ) {
				// As clang's -fstack-clash-protection does
				f.addFnAttr( "probe-stack", "inline-asm" );
			}
			if( stack_protector ) {
				f.addFnAttr( llvm::Attribute::StackProtectStrong );
			}
			// As clang does, so that IR and objects say what they were made for
			if( not cpu.empty( ) ) {
				f.addFnAttr( "target-cpu", cpu );
			}
			if( not features.empty( ) ) {
				f.addFnAttr( "target-features", features );
			}
			// Internal functions that are only ever called directly do not need the
			// C ABI.  Cold returning helpers preserve most registers so hot callers
			// do not spill around slow paths; other internal functions use fastcc
			if( f.hasLocalLinkage( ) and direct_calls_only( f ) and
			    not musttail_force_c.contains( &f ) ) {
				bool const in_musttail = musttail_adj.contains( &f );
				auto const cc = ( not in_musttail and preserve_most_ok and
				                  f.hasFnAttribute( llvm::Attribute::Cold ) and
				                  not f.doesNotReturn( ) )
				                  ? llvm::CallingConv::PreserveMost
				                  : llvm::CallingConv::Fast;
				f.setCallingConv( cc );
				for( auto *user : f.users( ) ) {
					llvm::cast<llvm::CallBase>( user )->setCallingConv( cc );
				}
			}
		}
		optimize( *module, *machine, options );

		if( options.warn_spills != WarnSpills::None ) {
			ctx.setDiagnosticHandler( std::make_unique<spill_diagnostic_handler>(
			  options.warn_spills, options.on_register_spill ) );
		}

		switch( options.kind ) {
		case OutputKind::IR: {
			auto error_code = std::error_code( );
			auto out = llvm::raw_fd_ostream(
			  options.output, error_code, llvm::sys::fs::OF_Text );
			if( error_code ) {
				return fail( "cannot write " + options.output + ": " +
				             error_code.message( ) );
			}
			module->print( out, nullptr );
			return true;
		}
		case OutputKind::Assembly:
			return write_assembly( *module, *machine, options.output );
		case OutputKind::Object:
			return write_code(
			  *module, *machine, llvm::CodeGenFileType::ObjectFile, options.output );
		case OutputKind::StaticLibrary: {
			auto object = llvm::SmallString<128>( );
			if( auto ec =
			      llvm::sys::fs::createTemporaryFile( "basically", "o", object );
			    ec ) {
				return fail( "cannot make a temporary file: " + ec.message( ) );
			}
			auto const path = std::string( object.str( ) );
			bool const ok =
			  write_code(
			    *module, *machine, llvm::CodeGenFileType::ObjectFile, path ) and
			  archive_static( path, options.output );
			(void)llvm::sys::fs::remove( path );
			return ok;
		}
		case OutputKind::Executable:
		case OutputKind::SharedLibrary: {
			bool const debug = options.debug;
			bool const darwin = triple.isOSDarwin( );
			// A macOS program's debugger reads the object file, so it is kept
			// when the debug information is not put in program.dSYM
			bool const keep_object = debug and darwin and not options.split_debug;
			auto path = options.output + ".o";
			if( not keep_object ) {
				auto object = llvm::SmallString<128>( );
				if( auto ec =
				      llvm::sys::fs::createTemporaryFile( "basically", "o", object );
				    ec ) {
					return fail( "cannot make a temporary file: " + ec.message( ) );
				}
				path = std::string( object.str( ) );
			}
			auto const libraries = take_libraries( *module );
			bool ok =
			  write_code(
			    *module, *machine, llvm::CodeGenFileType::ObjectFile, path ) and
			  link( triple, libraries, path, options );
			if( ok and debug and options.split_debug ) {
				if( darwin ) {
					ok = make_dsym( options.output );
				} else if( triple.isOSBinFormatELF( ) ) {
					ok = split_elf( options.output );
				}
			}
			if( not keep_object ) {
				(void)llvm::sys::fs::remove( path );
			}
			return ok;
		}
		}
		return false;
		}
	} // namespace

	bool emit( compiled_module &&mod, emit_options const &options ) {
		if( not mod.context or not mod.module ) {
			return fail( "empty module" );
		}
		return emit_module( *mod.context, std::move( mod.module ), options );
	}

	bool emit( std::string const &ir, emit_options const &options ) {
		auto ctx = llvm::LLVMContext( );
		auto diagnostic = llvm::SMDiagnostic( );
		auto module =
		  llvm::parseIR( llvm::MemoryBufferRef( ir, "program" ), diagnostic, ctx );
		if( not module ) {
			return fail( "the generated IR does not parse: " +
			             diagnostic.getMessage( ).str( ) );
		}
		return emit_module( ctx, std::move( module ), options );
	}
} // namespace daw::basically::compile
