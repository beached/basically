// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/compile/certain_violation.h"

#include <llvm/ADT/PostOrderIterator.h>
#include <llvm/Analysis/CFG.h>
#include <llvm/Analysis/ConstantFolding.h>
#include <llvm/Analysis/LoopInfo.h>
#include <llvm/Analysis/ScalarEvolution.h>
#include <llvm/Analysis/ValueTracking.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/InstIterator.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/IntrinsicInst.h>
#include <llvm/IR/Module.h>

#include <algorithm>
#include <deque>
#include <map>
#include <set>
#include <string_view>
#include <vector>

namespace daw::basically::compile {
	namespace {
		/// The calls that lead to a violation: from the function looked at, then
		/// from the function that one calls, and so on
		using call_chain = std::vector<llvm::CallBase const *>;

		enum class Outcome {
			/// It can return.  A violation can also stop it
			Returns,
			/// It always stops at a violation, or an error that nothing catches
			Violates,
			/// It may run forever, or end the program in another way
			Unknown
		};

		struct function_outcome {
			Outcome outcome = Outcome::Unknown;
			/// With Violates, the last violation that can be reached
			call_chain violation{ };
			/// The last THROW that can be reached, in it or what it calls, or null
			llvm::CallBase const *thrown = nullptr;
			/// Whether there are others
			bool is_only_throw = true;
			bool is_only = true;
		};

		/// Whether a call is of what prints a violation.  See
		/// generate_code_state::report_violation
		[[nodiscard]] bool is_report( llvm::Function const &f ) {
			return f.getName( ).starts_with( "basically.violation" );
		}

		/// Whether a function that is not in the module returns.  Tasks run the
		/// program's code, and any other function can end the program, as exit does
		[[nodiscard]] bool is_known_to_return( llvm::StringRef name ) {
			if( name.starts_with( "utf8proc_" ) ) {
				return true;
			}
			if( name.starts_with( "basically_" ) ) {
				return not name.starts_with( "basically_task" ) and
				       not name.starts_with( "basically_token" ) and
				       not name.starts_with( "basically_channel" );
			}
			static constexpr std::string_view c_functions[] = {
			  "malloc",           "aligned_alloc", "realloc", "free",   "calloc",
			  "memcpy",           "memmove",       "memset",  "memcmp", "bcmp",
			  "strlen",           "write",         "writev",  "read",   "dprintf",
			  "snprintf",         "perror",        "fopen",   "fclose", "fflush",
			  "ferror",           "fread",         "fwrite",  "remove", "strerror",
			  "__errno_location", "__error" };
			return std::ranges::contains( c_functions, std::string_view( name ) );
		}

		class violation_finder {
			llvm::FunctionAnalysisManager &analyses;
			std::map<llvm::Function const *, function_outcome> known{ };

			static void add_throw( function_outcome &result,
			                       llvm::CallBase const *thrown, bool is_only ) {
				if( thrown and thrown != result.thrown ) {
					result.is_only_throw = is_only and not result.thrown;
					result.thrown = thrown;
				}
			}

			/// What a call does.  With Violates, chain is the calls to it.  What it
			/// throws is added to caller
			[[nodiscard]] Outcome outcome_of( llvm::CallBase const &call,
			                                  call_chain &chain, bool &is_only,
			                                  function_outcome &caller ) {
				auto *callee = call.getCalledFunction( );
				if( not callee ) {
					// Through a pointer, or assembly
					return Outcome::Unknown;
				}
				if( callee->isIntrinsic( ) ) {
					if( callee->getIntrinsicID( ) != llvm::Intrinsic::trap ) {
						return Outcome::Returns;
					}
					chain = { &call };
					return Outcome::Violates;
				}
				if( callee->getName( ) == throw_marker ) {
					add_throw( caller, &call, true );
					return Outcome::Returns;
				}
				if( is_report( *callee ) or callee->getName( ) == uncaught_marker ) {
					chain = { &call };
					return Outcome::Violates;
				}
				if( callee->isDeclaration( ) ) {
					return is_known_to_return( callee->getName( ) ) ? Outcome::Returns
					                                                : Outcome::Unknown;
				}
				auto const &result = find( *callee );
				add_throw( caller, result.thrown, result.is_only_throw );
				if( result.outcome == Outcome::Violates ) {
					chain = { &call };
					chain.insert(
					  chain.end( ), result.violation.begin( ), result.violation.end( ) );
					is_only = result.is_only;
				}
				return result.outcome;
			}

			/// Where a block can go, without the ways a constant condition rules out
			[[nodiscard]] static std::vector<llvm::BasicBlock const *>
			successors_of( llvm::BasicBlock const &block ) {
				auto const *end = block.getTerminator( );
				if( auto const *branch = llvm::dyn_cast<llvm::BranchInst>( end );
				    branch and branch->isConditional( ) ) {
					if( auto const *condition =
					      llvm::dyn_cast<llvm::ConstantInt>( branch->getCondition( ) );
					    condition ) {
						return { branch->getSuccessor( condition->isZero( ) ? 1U : 0U ) };
					}
				}
				auto const all = llvm::successors( &block );
				return { all.begin( ), all.end( ) };
			}

			/// Whether every loop that can be reached is known to end
			[[nodiscard]] bool
			loops_end( llvm::Function &f,
			           std::set<llvm::BasicBlock const *> const &reached ) {
				auto const &loops = analyses.getResult<llvm::LoopAnalysis>( f );
				auto const order =
				  llvm::ReversePostOrderTraversal<llvm::Function const *>( &f );
				if( llvm::containsIrreducibleCFG<llvm::BasicBlock const *>( order,
				                                                            loops ) ) {
					return false;
				}
				for( auto const *loop : loops.getLoopsInPreorder( ) ) {
					if( not reached.contains( loop->getHeader( ) ) or
					    llvm::findOptionMDForLoop( loop, finite_loop_metadata ) ) {
						continue;
					}
					auto &counts = analyses.getResult<llvm::ScalarEvolutionAnalysis>( f );
					if( llvm::isa<llvm::SCEVCouldNotCompute>(
					      counts.getConstantMaxBackedgeTakenCount( loop ) ) ) {
						return false;
					}
				}
				return true;
			}

			[[nodiscard]] function_outcome work_out( llvm::Function &f ) {
				auto result = function_outcome( );
				auto reached =
				  std::set<llvm::BasicBlock const *>{ &f.getEntryBlock( ) };
				// The nearest blocks first.  A check that can fail is near where the
				// program goes on when it does not, so the violation that is always
				// reached is the furthest
				auto left = std::deque<llvm::BasicBlock const *>{ &f.getEntryBlock( ) };
				bool returns = false;
				while( not left.empty( ) ) {
					auto const &block = *left.front( );
					left.pop_front( );
					bool stops = false;
					for( auto const &instruction : block ) {
						auto const *call = llvm::dyn_cast<llvm::CallBase>( &instruction );
						if( not call ) {
							continue;
						}
						auto chain = call_chain( );
						bool is_only = true;
						auto const outcome = outcome_of( *call, chain, is_only, result );
						if( outcome == Outcome::Unknown ) {
							return { };
						}
						if( outcome == Outcome::Violates ) {
							result.is_only = is_only and result.violation.empty( );
							result.violation = std::move( chain );
							stops = true;
							break;
						}
					}
					if( stops ) {
						continue;
					}
					if( llvm::isa<llvm::ReturnInst>( block.getTerminator( ) ) ) {
						returns = true;
						continue;
					}
					auto const next = successors_of( block );
					if( next.empty( ) ) {
						// Such as after a loop that never ends
						return { };
					}
					for( auto const *successor : next ) {
						if( reached.insert( successor ).second ) {
							left.push_back( successor );
						}
					}
				}
				if( not loops_end( f, reached ) ) {
					return { };
				}
				result.outcome = returns ? Outcome::Returns : Outcome::Violates;
				return result;
			}

		public:
			explicit violation_finder( llvm::FunctionAnalysisManager &manager )
			  : analyses( manager ) {}

			[[nodiscard]] function_outcome const &find( llvm::Function &f ) {
				// Unknown while it is worked out, for one that calls itself
				auto const [position, is_new] = known.try_emplace( &f );
				if( is_new ) {
					position->second = work_out( f );
				}
				return position->second;
			}
		};

		/// The constant that a value in the function called by the last of the
		/// calls is when they are made, or null
		[[nodiscard]] llvm::Constant *
		constant_in( llvm::Value *value, call_chain const &calls, std::size_t depth,
		             llvm::DataLayout const &layout ) {
			while( auto *argument = llvm::dyn_cast<llvm::Argument>( value ) ) {
				if( depth == 0 or
				    argument->getArgNo( ) >= calls[depth - 1]->arg_size( ) ) {
					return nullptr;
				}
				--depth;
				value = calls[depth]->getArgOperand( argument->getArgNo( ) );
			}
			if( auto *load = llvm::dyn_cast<llvm::LoadInst>( value ); load ) {
				auto *from = load->getPointerOperand( );
				auto offset =
				  llvm::APInt( layout.getIndexTypeSizeInBits( from->getType( ) ), 0 );
				from = from->stripAndAccumulateConstantOffsets( layout, offset, true );
				auto *memory = constant_in( from, calls, depth, layout );
				return memory ? llvm::ConstantFoldLoadFromConstPtr(
				                  memory, load->getType( ), offset, layout )
				              : nullptr;
			}
			return llvm::dyn_cast<llvm::Constant>( value );
		}

		[[nodiscard]] std::optional<std::string>
		text_of( llvm::Constant const *units ) {
			auto text = llvm::StringRef( );
			if( not units or not llvm::getConstantStringInfo( units, text ) ) {
				return std::nullopt;
			}
			return text.str( );
		}

		/// The first call in f of a function whose name starts with name, and
		/// for which is_wanted
		template<typename Wanted>
		[[nodiscard]] llvm::CallBase const *find_call( llvm::Function const &f,
		                                               llvm::StringRef name,
		                                               Wanted is_wanted ) {
			for( auto const &instruction : llvm::instructions( f ) ) {
				auto const *call = llvm::dyn_cast<llvm::CallBase>( &instruction );
				auto const *callee = call ? call->getCalledFunction( ) : nullptr;
				if( callee and callee->getName( ).starts_with( name ) and
				    is_wanted( *call ) ) {
					return call;
				}
			}
			return nullptr;
		}

		/// A message with its numbers in place of each %lld, or empty when one is
		/// not known
		[[nodiscard]] std::string
		numbers_message( llvm::CallBase const &print, call_chain const &calls,
		                 llvm::DataLayout const &layout ) {
			constexpr unsigned format_argument = 2;
			constexpr auto place = std::string_view( "%lld" );
			auto text = text_of( constant_in( print.getArgOperand( format_argument ),
			                                  calls,
			                                  calls.size( ),
			                                  layout ) );
			if( not text ) {
				return { };
			}
			auto argument = format_argument + 1U;
			for( auto at = text->find( place ); at != std::string::npos;
			     at = text->find( place, at ) ) {
				auto const *number = argument < print.arg_size( )
				                       ? llvm::dyn_cast_or_null<llvm::ConstantInt>(
				                           constant_in( print.getArgOperand( argument ),
				                                        calls,
				                                        calls.size( ),
				                                        layout ) )
				                       : nullptr;
				if( not number ) {
					return { };
				}
				auto const shown = std::to_string( number->getSExtValue( ) );
				text->replace( at, place.size( ), shown );
				at += shown.size( );
				++argument;
			}
			return *text;
		}

		/// Reads a place, "path:line"
		void read_place( certain_violation &result,
		                 std::optional<std::string> const &where ) {
			auto const colon = where ? where->rfind( ':' ) : std::string::npos;
			auto line = std::uint32_t{ 0 };
			if( colon != std::string::npos and not llvm::StringRef( *where )
			                                         .drop_front( colon + 1 )
			                                         .getAsInteger( 10, line ) ) {
				result.path = where->substr( 0, colon );
				result.line = line;
			}
		}

		/// Reads what the violation would print from the constants it is given.
		/// The optimizer can have put those in the function that prints, in place
		/// of its parameters, so they are read from its calls
		void describe( certain_violation &result, call_chain calls,
		               llvm::DataLayout const &layout ) {
			auto const *report = calls.back( )->getCalledFunction( );
			auto any = []( llvm::CallBase const & ) {
				return true;
			};
			bool const has_numbers =
			  report->getName( ).starts_with( "basically.violation.numbers" );
			if( has_numbers ) {
				if( auto const *print = find_call( *report, "snprintf", any ); print ) {
					result.what = numbers_message( *print, calls, layout );
				}
				auto const *inner = find_call( *report, "basically.violation", any );
				if( not inner ) {
					return;
				}
				calls.push_back( inner );
				report = inner->getCalledFunction( );
			}
			if( report->getName( ).starts_with( "basically.violation.prefixed" ) ) {
				auto const *with_place =
				  find_call( *report, "dprintf", []( llvm::CallBase const &call ) {
					  return call.arg_size( ) == 7;
				  } );
				auto const *print =
				  with_place ? with_place : find_call( *report, "dprintf", any );
				if( not print ) {
					return;
				}
				auto const constant_argument = [&]( unsigned n ) {
					return constant_in(
					  print->getArgOperand( n ), calls, calls.size( ), layout );
				};
				if( with_place ) {
					read_place( result, text_of( constant_argument( 2 ) ) );
				}
				auto const prefix =
				  text_of( constant_argument( with_place ? 3U : 2U ) );
				if( prefix ) {
					result.what = *prefix;
				}
				return;
			}
			// dprintf( 2, "%s: %.*s%s\n", place, size, units, in ), or without a
			// place dprintf( 2, "%.*s\n", size, units )
			auto const *with_place =
			  find_call( *report, "dprintf", []( llvm::CallBase const &call ) {
				  return call.arg_size( ) == 6;
			  } );
			auto const *print =
			  with_place ? with_place : find_call( *report, "dprintf", any );
			if( not print ) {
				return;
			}
			auto const constant_argument = [&]( unsigned n ) {
				return constant_in(
				  print->getArgOperand( n ), calls, calls.size( ), layout );
			};
			if( with_place ) {
				read_place( result, text_of( constant_argument( 2 ) ) );
			}
			if( not has_numbers ) {
				auto const units = with_place ? 4U : 3U;
				auto const *size = llvm::dyn_cast_or_null<llvm::ConstantInt>(
				  constant_argument( units - 1U ) );
				auto text = text_of( constant_argument( units ) );
				if( size and text ) {
					result.what = text->substr( 0, size->getZExtValue( ) );
				}
			}
		}
	} // namespace

	bool remove_markers( llvm::Module &module ) {
		bool found = false;
		for( auto const *name : { throw_marker, uncaught_marker } ) {
			auto *marker = module.getFunction( name );
			if( not marker ) {
				continue;
			}
			found = true;
			for( auto *user : llvm::make_early_inc_range( marker->users( ) ) ) {
				llvm::cast<llvm::CallBase>( user )->eraseFromParent( );
			}
			marker->eraseFromParent( );
		}
		return found;
	}

	std::optional<certain_violation>
	find_certain_violation( llvm::Module &module,
	                        llvm::FunctionAnalysisManager &analyses ) {
		auto *main = module.getFunction( "main" );
		if( not main or main->isDeclaration( ) ) {
			return std::nullopt;
		}
		auto finder = violation_finder( analyses );
		auto const &found = finder.find( *main );
		if( found.outcome != Outcome::Violates ) {
			return std::nullopt;
		}
		auto result = certain_violation( );
		result.is_only = found.is_only;
		auto const *callee = found.violation.back( )->getCalledFunction( );
		if( callee->getName( ) == uncaught_marker ) {
			result.is_error = true;
			if( found.thrown ) {
				result.is_only = result.is_only and found.is_only_throw;
				auto constant_argument = [&]( unsigned n ) {
					return llvm::dyn_cast<llvm::Constant>(
					  found.thrown->getArgOperand( n ) );
				};
				read_place( result, text_of( constant_argument( 0 ) ) );
				result.what =
				  text_of( constant_argument( 1 ) ).value_or( std::string( ) );
			}
		} else if( is_report( *callee ) ) {
			describe( result, found.violation, module.getDataLayout( ) );
		}
		return result;
	}
} // namespace daw::basically::compile
