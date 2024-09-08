// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <daw/daw_unique_ptr.h>

#include <llvm/ADT/APFloat.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/IR/BasicBlock.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/DerivedTypes.h>
#include <llvm/IR/Function.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Type.h>
#include <llvm/IR/Verifier.h>
#include <map>
#include <string>

namespace daw::basically::compile {
	struct generate_code_state {
		llvm::LLVMContext ctx{ };
		llvm::IRBuilder<> builder{ ctx };
		daw::unique_ptr<llvm::Module> module =
		  daw::make_unique<llvm::Module>( "basically", ctx );
		std::map<std::string, llvm::Value *> named_values{ };

		explicit generate_code_state( ) = default;
	};
} // namespace daw::basically::compile
