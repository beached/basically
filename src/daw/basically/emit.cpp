// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/compile/emit.h"

#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/LegacyPassManager.h>
#include <llvm/IR/Metadata.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Verifier.h>
#include <llvm/IRReader/IRReader.h>
#include <llvm/MC/TargetRegistry.h>
#include <llvm/Passes/PassBuilder.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/SourceMgr.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Support/raw_ostream.h>
#include <llvm/Target/TargetMachine.h>
#include <llvm/Target/TargetOptions.h>
#include <llvm/TargetParser/Host.h>
#include <llvm/TargetParser/Triple.h>

#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// BASICALLY_LIBRARY_DIRS: the directories of the libraries every program can
// use, utf8proc and the runtime library, written by the build
#include "basically_library_dirs.h"

namespace daw::basically::compile {
	namespace {
		bool fail( std::string const &message ) {
			std::cerr << "Error: " << message << '\n';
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
				features += ( feature.second ? "+" : "-" ) + feature.first( ).str( ) + ",";
			}
			// Features given after native change it
			features += options.features;
			return { host.str( ), features };
		}

		void optimize( llvm::Module &module, llvm::TargetMachine &machine, OptimizeLevel level ) {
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
			auto const pass = pass_level( level );
			auto pipeline = level == OptimizeLevel::O0 ? builder.buildO0DefaultPipeline( pass )
			                                           : builder.buildPerModuleDefaultPipeline( pass );
			pipeline.run( module, modules );
		}

		/// Writes the module as an object file or assembly to path
		[[nodiscard]] bool write_code( llvm::Module &module, llvm::TargetMachine &machine,
		                               llvm::CodeGenFileType type, std::string const &path ) {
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

		[[nodiscard]] std::vector<std::string> split_dirs( std::string const &dirs ) {
			auto result = std::vector<std::string>( );
			auto start = std::size_t{ 0 };
			while( start < dirs.size( ) ) {
				auto end = dirs.find( ';', start );
				if( end == std::string::npos ) {
					end = dirs.size( );
				}
				if( end > start ) {
					result.push_back( dirs.substr( start, end - start ) );
				}
				start = end + 1;
			}
			return result;
		}

		/// Links the object file into an executable with the linker
		[[nodiscard]] bool link( llvm::Module const &module, std::string const &object,
		                         emit_options const &options ) {
			auto linker = llvm::sys::findProgramByName( options.linker );
			if( not linker ) {
				return fail( "cannot find the linker " + options.linker );
			}
			auto args = std::vector<std::string>{ options.linker, object, "-o", options.output };
			auto dirs = options.library_dirs;
			for( auto const &dir : split_dirs( BASICALLY_LIBRARY_DIRS ) ) {
				dirs.push_back( dir );
			}
			for( auto const &dir : dirs ) {
				args.push_back( "-L" + dir );
				// So that the program finds the libraries when it runs
				args.push_back( "-Wl,-rpath," + dir );
			}
			if( auto const *libraries = module.getNamedMetadata( "llvm.dependent-libraries" ) ) {
				for( auto const *node : libraries->operands( ) ) {
					auto const name = llvm::cast<llvm::MDString>( node->getOperand( 0 ) )->getString( );
					args.push_back( "-l" + name.str( ) );
				}
			}
			auto refs = std::vector<llvm::StringRef>( args.begin( ), args.end( ) );
			auto message = std::string( );
			auto const result = llvm::sys::ExecuteAndWait( *linker, refs, std::nullopt, { }, 0, 0, &message );
			if( result != 0 ) {
				return fail( "linking failed" + ( message.empty( ) ? std::string( ) : ": " + message ) );
			}
			return true;
		}
	} // namespace

	namespace {
		/// The target machine options ask for, or null after writing why there is
		/// none
		[[nodiscard]] std::unique_ptr<llvm::TargetMachine>
		make_machine( emit_options const &options, llvm::Triple &triple ) {
			llvm::InitializeAllTargetInfos( );
			llvm::InitializeAllTargets( );
			llvm::InitializeAllTargetMCs( );
			llvm::InitializeAllAsmPrinters( );
			llvm::InitializeAllAsmParsers( );
			triple = llvm::Triple( options.target.empty( ) ? llvm::sys::getDefaultTargetTriple( )
			                                               : llvm::Triple::normalize( options.target ) );
			auto error = std::string( );
			auto const *target = llvm::TargetRegistry::lookupTarget( triple, error );
			if( not target ) {
				(void)fail( error );
				return nullptr;
			}
			auto const [cpu, features] = cpu_and_features( options );
			auto machine = std::unique_ptr<llvm::TargetMachine>( target->createTargetMachine(
			  triple, cpu, features, llvm::TargetOptions( ), llvm::Reloc::PIC_, std::nullopt,
			  codegen_level( options.optimize ) ) );
			if( not machine ) {
				(void)fail( "cannot generate code for " + triple.str( ) );
			}
			return machine;
		}
	} // namespace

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

	bool emit( std::string const &ir, emit_options const &options ) {
		auto ctx = llvm::LLVMContext( );
		auto triple = llvm::Triple( );
		auto machine = make_machine( options, triple );
		if( not machine ) {
			return false;
		}
		auto const [cpu, features] = cpu_and_features( options );
		auto diagnostic = llvm::SMDiagnostic( );
		auto module =
		  llvm::parseIR( llvm::MemoryBufferRef( ir, "program" ), diagnostic, ctx );
		if( not module ) {
			return fail( "the generated IR does not parse: " + diagnostic.getMessage( ).str( ) );
		}
		module->setTargetTriple( triple );
		module->setDataLayout( machine->createDataLayout( ) );
		// Nothing unwinds: a THROW returns normally with the error in a slot, and
		// C functions, including LIB ones and the runtime library's, do not throw.
		// A foreign exception that reaches Basically code then stops the program,
		// as it would skip destructors.  Functions defined here keep unwind tables,
		// as clang's do, for debuggers, profilers and stack traces
		for( auto &f : *module ) {
			if( f.isIntrinsic( ) ) {
				continue;
			}
			f.addFnAttr( llvm::Attribute::NoUnwind );
			if( f.isDeclaration( ) ) {
				continue;
			}
			f.setUWTableKind( llvm::UWTableKind::Async );
			// As clang does, so that IR and objects say what they were made for
			if( not cpu.empty( ) ) {
				f.addFnAttr( "target-cpu", cpu );
			}
			if( not features.empty( ) ) {
				f.addFnAttr( "target-features", features );
			}
		}
		optimize( *module, *machine, options.optimize );

		switch( options.kind ) {
		case OutputKind::IR: {
			auto error_code = std::error_code( );
			auto out = llvm::raw_fd_ostream( options.output, error_code, llvm::sys::fs::OF_Text );
			if( error_code ) {
				return fail( "cannot write " + options.output + ": " + error_code.message( ) );
			}
			module->print( out, nullptr );
			return true;
		}
		case OutputKind::Assembly:
			return write_code( *module, *machine, llvm::CodeGenFileType::AssemblyFile,
			                   options.output );
		case OutputKind::Object:
			return write_code( *module, *machine, llvm::CodeGenFileType::ObjectFile,
			                   options.output );
		case OutputKind::Executable: {
			auto object = llvm::SmallString<128>( );
			if( auto ec = llvm::sys::fs::createTemporaryFile( "basically", "o", object ); ec ) {
				return fail( "cannot make a temporary file: " + ec.message( ) );
			}
			auto const path = std::string( object.str( ) );
			bool const ok = write_code( *module, *machine, llvm::CodeGenFileType::ObjectFile, path ) and
			                link( *module, path, options );
			(void)llvm::sys::fs::remove( path );
			return ok;
		}
		}
		return false;
	}
} // namespace daw::basically::compile
