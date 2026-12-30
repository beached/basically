// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/ADT/SmallString.h>
#include <llvm/BinaryFormat/Dwarf.h>
#include <llvm/IR/DebugInfoMetadata.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/Path.h>

namespace daw::basically::compile {
	namespace {
		[[nodiscard]] llvm::DIFile *make_file( llvm::DIBuilder &debug,
		                                       std::string const &path ) {
			auto absolute = llvm::SmallString<256>( path );
			(void)llvm::sys::fs::make_absolute( absolute );
			return debug.createFile( llvm::sys::path::filename( absolute ),
			                         llvm::sys::path::parent_path( absolute ) );
		}
	} // namespace

	void generate_code_state::debug_begin( std::vector<std::string> const &paths,
	                                       bool locations_only ) {
		debug = std::make_unique<llvm::DIBuilder>( *module );
		debug_locations_only = locations_only;
		for( auto const &path : paths ) {
			debug_files.push_back( make_file( *debug, path ) );
		}
		debug_program_file = debug_files.front( );
		// Debuggers have no Basically language.  C's expressions work on its
		// values: members with ., elements with [] and arrays of them with @
		// No name index, as with clang for gdb, which does not read LLVM's.  The
		// producer starts with clang, as rustc's does, so that gdb trusts the
		// line table to say where a function's prologue ends
		auto const emission_kind =
		  locations_only ? llvm::DICompileUnit::DebugEmissionKind::NoDebug
		                 : llvm::DICompileUnit::DebugEmissionKind::FullDebug;
		debug_unit =
		  debug->createCompileUnit( llvm::dwarf::DW_LANG_C11,
		                            debug_program_file,
		                            "clang LLVM (basically)",
		                            false,
		                            "",
		                            0,
		                            { },
		                            emission_kind,
		                            0,
		                            true,
		                            false,
		                            llvm::DICompileUnit::DebugNameTableKind::None );
		module->addModuleFlag( llvm::Module::Warning,
		                       "Debug Info Version",
		                       llvm::DEBUG_METADATA_VERSION );
		module->addModuleFlag( llvm::Module::Warning, "Dwarf Version", 5 );
	}

	void generate_code_state::debug_begin_function(
	  ast::ASTNodeStatementFunctionUser const &f, llvm::Function *func ) {
		if( not debug ) {
			return;
		}
		auto *file = debug_files.at( static_cast<std::size_t>( f.file ) );
		auto *type =
		  debug->createSubroutineType( debug->getOrCreateTypeArray( { } ) );
		auto name = f.name;
		if( f.owner ) {
			// As the debugger would write a member function
			name = f.owner->name + "::" + name;
		}
		debug_function =
		  debug->createFunction( file,
		                         name,
		                         { },
		                         file,
		                         f.line,
		                         type,
		                         f.line,
		                         llvm::DINode::FlagPrototyped,
		                         llvm::DISubprogram::SPFlagDefinition |
		                           llvm::DISubprogram::SPFlagLocalToUnit );
		func->setSubprogram( debug_function );
		// The parameters are stored with no line, as clang does, so that a
		// debugger stops after them, at the first statement
		builder.SetCurrentDebugLocation( llvm::DebugLoc( ) );
	}

	void generate_code_state::debug_begin_entry( llvm::Function *func,
	                                             std::uint32_t line,
	                                             ast::SourceFile file_id ) {
		if( not debug ) {
			return;
		}
		// Every instruction of C's main or an export wrapper is at the function's
		// line.  The functions the compiler makes otherwise, such as the copy and
		// destroy functions, have no debug information, so a debugger steps over
		// them
		auto *file = debug_files.at( static_cast<std::size_t>( file_id ) );
		auto *type =
		  debug->createSubroutineType( debug->getOrCreateTypeArray( { } ) );
		debug_function = debug->createFunction(
		  file,
		  func->getName( ),
		  { },
		  file,
		  line,
		  type,
		  line,
		  llvm::DINode::FlagArtificial | llvm::DINode::FlagPrototyped,
		  llvm::DISubprogram::SPFlagDefinition );
		func->setSubprogram( debug_function );
		builder.SetCurrentDebugLocation(
		  llvm::DILocation::get( ctx, line, 0, debug_function ) );
	}

	void generate_code_state::debug_line( std::uint32_t line ) {
		if( debug_function and line != 0 ) {
			builder.SetCurrentDebugLocation(
			  llvm::DILocation::get( ctx, line, 0, debug_function ) );
		}
	}

	void generate_code_state::debug_end_function( ) {
		debug_function = nullptr;
		builder.SetCurrentDebugLocation( llvm::DebugLoc( ) );
	}

	void generate_code_state::debug_location( ast::ASTNode const &node ) {
		// Nodes the compiler made have no line, and stay at the last one
		if( debug_function and node.line != 0 ) {
			builder.SetCurrentDebugLocation(
			  llvm::DILocation::get( ctx, node.line, 0, debug_function ) );
		}
	}

	void generate_code_state::debug_variable( ast::ASTNode const &decl,
	                                          std::string const &name,
	                                          check::TypePtr t,
	                                          llvm::Value *address,
	                                          unsigned arg ) {
		if( not debug_function or debug_locations_only ) {
			return;
		}
		auto const line = decl.line != 0 ? decl.line : debug_function->getLine( );
		auto *file = debug_function->getFile( );
		auto *type = debug_type( t );
		auto *variable =
		  arg == 0
		    ? static_cast<llvm::DILocalVariable *>( debug->createAutoVariable(
		        debug_function, name, file, line, type, true ) )
		    : debug->createParameterVariable(
		        debug_function, name, arg, file, line, type, true );
		auto *expression = debug->createExpression( );
		if( llvm::isa<llvm::Argument>( address ) or
		    llvm::isa<llvm::LoadInst>( address ) ) {
			// A pointer the function was given, such as self or a parameter passed
			// by pointer.  It is kept in memory, as its register is soon reused,
			// and the variable is what it points to
			auto *slot = create_local( address->getType( ), name + ".address" );
			builder.CreateStore( address, slot );
			address = slot;
			expression = debug->createExpression(
			  llvm::ArrayRef<std::uint64_t>{ llvm::dwarf::DW_OP_deref } );
		}
		debug->insertDeclare( address,
		                      variable,
		                      expression,
		                      llvm::DILocation::get( ctx, line, 0, debug_function ),
		                      builder.GetInsertBlock( ) );
	}

	llvm::DIType *generate_code_state::debug_type( check::TypePtr t ) {
		if( auto it = debug_types.find( t ); it != debug_types.end( ) ) {
			return it->second;
		}
		auto const &layout = module->getDataLayout( );
		auto const info = check::get_type_info( t );
		auto const name = t->display_name( );
		auto bits_of = [&]( llvm::Type *type ) {
			return layout.getTypeAllocSizeInBits( type ).getFixedValue( );
		};
		auto basic = [&]( unsigned encoding ) -> llvm::DIType * {
			return debug_types[t] = debug->createBasicType(
			         name, bits_of( llvm_type( t ) ), encoding );
		};
		switch( info.kind ) {
		case check::TypeKind::Boolean:
			return basic( llvm::dwarf::DW_ATE_boolean );
		case check::TypeKind::SignedInteger:
			return basic( llvm::dwarf::DW_ATE_signed );
		case check::TypeKind::UnsignedInteger:
		case check::TypeKind::Byte:
			return basic( llvm::dwarf::DW_ATE_unsigned );
		case check::TypeKind::Char8:
			// Shown as characters
			return basic( llvm::dwarf::DW_ATE_unsigned_char );
		case check::TypeKind::CodePoint:
			return basic( llvm::dwarf::DW_ATE_UTF );
		case check::TypeKind::Enum: {
			// A debugger shows the names
			auto values = std::vector<llvm::Metadata *>( );
			bool const is_signed = check::lane_is_signed( t );
			for( auto const &v : t->enum_decl->values ) {
				values.push_back( debug->createEnumerator(
				  v.name, static_cast<std::uint64_t>( v.number ), not is_signed ) );
			}
			auto const size = bits_of( llvm_type( t ) );
			return debug_types[t] = debug->createEnumerationType(
			         debug_unit,
			         name,
			         debug_program_file,
			         t->enum_decl->line,
			         size,
			         static_cast<std::uint32_t>( size ),
			         debug->getOrCreateArray( values ),
			         debug_type( prog->types.find( t->enum_decl->underlying, 0 ) ) );
		}
		case check::TypeKind::Float:
			return basic( llvm::dwarf::DW_ATE_float );
		case check::TypeKind::Handle:
			return debug_types[t] = debug->createPointerType(
			         nullptr, layout.getPointerSizeInBits( ), 0, std::nullopt, name );
		case check::TypeKind::Any: {
			// The type of the error, as a number, and the error
			auto *any = debug->createStructType( debug_unit,
			                                     name,
			                                     debug_program_file,
			                                     0,
			                                     bits_of( error_type( ) ),
			                                     128,
			                                     llvm::DINode::FlagZero,
			                                     nullptr,
			                                     debug->getOrCreateArray( { } ) );
			auto const int64 = prog->types.find( "Int64", 0 );
			auto *tag = debug->createMemberType( any,
			                                     "type",
			                                     debug_program_file,
			                                     0,
			                                     64,
			                                     64,
			                                     0,
			                                     llvm::DINode::FlagZero,
			                                     debug_type( int64 ) );
			debug->replaceArrays( any, debug->getOrCreateArray( { tag } ) );
			return debug_types[t] = any;
		}
		case check::TypeKind::Vector: {
			// The lanes, as an array of the element type
			auto *vector = llvm::cast<llvm::FixedVectorType>( llvm_type( t ) );
			auto const element =
			  prog->types.find( check::vector_element_name( t ), 0 );
			auto *lane =
			  element ? debug_type( element )
			          : debug->createBasicType( check::vector_element_name( t ),
			                                    bits_of( vector->getElementType( ) ),
			                                    llvm::dwarf::DW_ATE_boolean );
			return debug_types[t] = debug->createVectorType(
			         bits_of( vector ),
			         static_cast<std::uint32_t>(
			           layout.getABITypeAlign( vector ).value( ) * 8U ),
			         lane,
			         debug->getOrCreateArray(
			           { debug->getOrCreateSubrange( 0, info.lanes ) } ) );
		}
		case check::TypeKind::FixedArray: {
			// A C array, with a range for each size, so a debugger shows a[1][2]
			auto *array = llvm_type( t );
			auto ranges = std::vector<llvm::Metadata *>( );
			for( auto const e : t->extents ) {
				ranges.push_back( debug->getOrCreateSubrange( 0, e ) );
			}
			return debug_types[t] = debug->createArrayType(
			         bits_of( array ),
			         static_cast<std::uint32_t>(
			           layout.getABITypeAlign( array ).value( ) * 8U ),
			         debug_type( element_of( t ) ),
			         debug->getOrCreateArray( ranges ) );
		}
		case check::TypeKind::Array:
		case check::TypeKind::Class:
			break;
		}
		// An array or a class.  It is made before its members, which can refer to
		// it, e.g. a class with an array of itself
		auto *st = llvm::cast<llvm::StructType>( llvm_type( t ) );
		auto const *struct_layout = layout.getStructLayout( st );
		bool const is_union =
		  info.kind == check::TypeKind::Class and
		  class_info( t ).decl->layout == ast::ClassLayout::Union;
		auto const align =
		  static_cast<std::uint32_t>( layout.getABITypeAlign( st ).value( ) * 8U );
		auto *composite =
		  is_union ? debug->createUnionType( debug_unit,
		                                     name,
		                                     debug_program_file,
		                                     0,
		                                     bits_of( st ),
		                                     align,
		                                     llvm::DINode::FlagZero,
		                                     debug->getOrCreateArray( { } ) )
		           : debug->createStructType( debug_unit,
		                                      name,
		                                      debug_program_file,
		                                      0,
		                                      bits_of( st ),
		                                      align,
		                                      llvm::DINode::FlagZero,
		                                      nullptr,
		                                      debug->getOrCreateArray( { } ) );
		debug_types[t] = composite;
		auto members = std::vector<llvm::Metadata *>( );
		auto member = [&]( std::string const &member_name,
		                   unsigned index,
		                   llvm::DIType *type ) {
			members.push_back( debug->createMemberType(
			  composite,
			  member_name,
			  debug_program_file,
			  0,
			  bits_of( st->getElementType( index ) ),
			  static_cast<std::uint32_t>(
			    layout.getABITypeAlign( st->getElementType( index ) ).value( ) * 8U ),
			  struct_layout->getElementOffsetInBits( index ),
			  llvm::DINode::FlagZero,
			  type ) );
		};
		if( info.kind == check::TypeKind::Array ) {
			// The elements, how many there are, and how many there is room for.  In
			// a debugger, a.elements[0]@a.size shows them all
			auto const element = prog->types.find( t->identifier, 0 );
			auto const int64 = prog->types.find( "Int64", 0 );
			daw_fail_if( not element or not int64,
			             "Unexpected array without its element type" );
			member( "elements",
			        0,
			        debug->createPointerType( debug_type( element ),
			                                  layout.getPointerSizeInBits( ) ) );
			member( "size", 1, debug_type( int64 ) );
			member( "capacity", 2, debug_type( int64 ) );
			member(
			  "alignment_log2", 3, debug_type( prog->types.find( "UInt8", 0 ) ) );
			if( t->rank > 1 ) {
				auto *extents = st->getElementType( 4 );
				member( "extents",
				        4,
				        debug->createArrayType(
				          bits_of( extents ),
				          static_cast<std::uint32_t>(
				            layout.getABITypeAlign( extents ).value( ) * 8U ),
				          debug_type( int64 ),
				          debug->getOrCreateArray(
				            { debug->getOrCreateSubrange( 0, t->rank ) } ) ) );
			}
		} else if( class_info( t ).decl->layout == ast::ClassLayout::Variant ) {
			// The tag, and each payload at the same place
			auto const &ci = class_info( t );
			member( "tag", 0, debug_type( prog->types.find( "UInt8", 0 ) ) );
			for( auto const *m : ci.members ) {
				auto *held = llvm_type( m->checked_type );
				members.push_back( debug->createMemberType(
				  composite,
				  m->identifier->identifier_name,
				  debug_program_file,
				  0,
				  bits_of( held ),
				  static_cast<std::uint32_t>( layout.getABITypeAlign( held ).value( ) *
				                              8U ),
				  struct_layout->getElementOffsetInBits( member_index.at( m ) ),
				  llvm::DINode::FlagZero,
				  debug_type( m->checked_type ) ) );
			}
		} else {
			for( auto const *m : class_info( t ).members ) {
				auto *type = debug_type( m->checked_type );
				if( is_union ) {
					auto *held = llvm_type( m->checked_type );
					members.push_back( debug->createMemberType(
					  composite,
					  m->identifier->identifier_name,
					  debug_program_file,
					  0,
					  bits_of( held ),
					  static_cast<std::uint32_t>(
					    layout.getABITypeAlign( held ).value( ) * 8U ),
					  0,
					  llvm::DINode::FlagZero,
					  type ) );
					continue;
				}
				member(
				  m->identifier->identifier_name,
				  member_index.at( m ),
				  class_info( t ).is_boxed
				    ? debug->createPointerType( type, layout.getPointerSizeInBits( ) )
				    : type );
			}
		}
		debug->replaceArrays( composite, debug->getOrCreateArray( members ) );
		return composite;
	}

	void generate_code_state::debug_finish( ) {
		if( debug ) {
			debug->finalize( );
		}
	}
} // namespace daw::basically::compile
