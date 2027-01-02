# Tests the compiler's output modes and targets with one program
# Arguments: COMPILER, SOURCE, WORK_DIR
file( REMOVE_RECURSE "${WORK_DIR}" )
file( MAKE_DIRECTORY "${WORK_DIR}" )

# Runs the compiler in WORK_DIR with the arguments, which must work
function( compile )
	execute_process( COMMAND "${COMPILER}" ${ARGN} "${SOURCE}"
	                 WORKING_DIRECTORY "${WORK_DIR}"
	                 OUTPUT_VARIABLE out
	                 ERROR_VARIABLE errors
	                 RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "basically ${ARGN} failed:\n${errors}" )
	endif()
	set( compile_output "${out}" PARENT_SCOPE )
endfunction()

# Fails unless the file exists and holds the text
function( expect_in file text )
	if( NOT EXISTS "${WORK_DIR}/${file}" )
		message( FATAL_ERROR "${file} was not written" )
	endif()
	file( READ "${WORK_DIR}/${file}" content )
	string( FIND "${content}" "${text}" found )
	if( found EQUAL -1 )
		message( FATAL_ERROR "${file} does not hold '${text}'" )
	endif()
endfunction()

# Fails unless the file exists and matches the regex
function( expect_match file pattern )
	if( NOT EXISTS "${WORK_DIR}/${file}" )
		message( FATAL_ERROR "${file} was not written" )
	endif()
	file( READ "${WORK_DIR}/${file}" content )
	if( NOT content MATCHES "${pattern}" )
		message( FATAL_ERROR "${file} does not match '${pattern}'" )
	endif()
endfunction()

# Without options: an executable named after the source
compile( )
execute_process( COMMAND "${WORK_DIR}/hello_world" OUTPUT_VARIABLE out RESULT_VARIABLE result )
if( NOT result EQUAL 0 OR NOT out STREQUAL "Hello, World!\n" )
	message( FATAL_ERROR "hello_world printed '${out}' and exited with ${result}" )
endif()

# Each kind of output, with its default name
compile( -c )
expect_in( hello_world.o "ELF" )
compile( -S -O2 )
expect_in( hello_world.s "writev" )
compile( --emit-llvm -O2 )
expect_in( hello_world.ll "define" )
# Printing a literal: the loop that writes it is not part of Main, and as
# writing does not change the String, there is nothing to free
expect_in( hello_world.ll "__WriteAllLine" )
file( READ "${WORK_DIR}/hello_world.ll" content )
string( FIND "${content}" "@free(" found )
if( NOT found EQUAL -1 )
	message( FATAL_ERROR "Printing a literal has code to free memory" )
endif()

# Keep the program's Main separate from the C entry point even at -O2
compile( --emit-llvm -O2 -fno-inline -o no_inline.ll )
expect_in( no_inline.ll "@\"Main(" )

# Nothing unwinds, so every function and declaration is nounwind.  Functions
# defined by the program keep unwind tables for debuggers and profilers
compile( --emit-llvm -O0 -o attributes.ll )
file( STRINGS "${WORK_DIR}/attributes.ll" groups REGEX "^attributes #" )
foreach( group IN LISTS groups )
	string( FIND "${group}" "nounwind" found )
	if( found EQUAL -1 )
		message( FATAL_ERROR "An attribute group is not nounwind: ${group}" )
	endif()
endforeach()
expect_in( attributes.ll "nounwind uwtable" )
expect_in( hello_world.s ".cfi_startproc" )

# A large frame is probed a page at a time, unless that is turned off
expect_in( attributes.ll "\"probe-stack\"=\"inline-asm\"" )
compile( --emit-llvm -O0 -fno-stack-clash-protection -o no_probes.ll )
file( READ "${WORK_DIR}/no_probes.ll" content )
string( FIND "${content}" "probe-stack" found )
if( NOT found EQUAL -1 )
	message( FATAL_ERROR "-fno-stack-clash-protection left stack probes" )
endif()

# Canaries are only on when asked for, and the last option for a check wins
function( check_hardening canaries probes )
	compile( --emit-llvm -O0 ${ARGN} -o hardening.ll )
	file( READ "${WORK_DIR}/hardening.ll" content )
	foreach( pair "sspstrong;${canaries}" "probe-stack;${probes}" )
		list( GET pair 0 attribute )
		list( GET pair 1 wanted )
		string( FIND "${content}" "${attribute}" found )
		if( ( found EQUAL -1 AND wanted ) OR ( NOT found EQUAL -1 AND NOT wanted ) )
			message( FATAL_ERROR "With '${ARGN}', expected ${attribute} to be ${wanted}" )
		endif()
	endforeach()
endfunction()
check_hardening( OFF ON )
check_hardening( ON ON -fstack-protector-strong )
check_hardening( ON ON -fhardened )
check_hardening( OFF ON -fhardened -fno-stack-protector )
check_hardening( ON OFF -fhardened -fno-stack-clash-protection )
check_hardening( OFF OFF -fno-hardened )
check_hardening( ON OFF -fno-hardened -fstack-protector-strong )
check_hardening( OFF ON -fstack-protector-strong -fno-hardened -fstack-clash-protection )

# Hardened also checks what the library otherwise only assumes when optimizing
file( WRITE "${WORK_DIR}/is_debug.bas" "function Main( _ as String[] ) as Int32
	std.io.println( \"{}\", std.target.is_debug )
	return 0
endfunction
" )
function( check_is_debug wanted )
	execute_process( COMMAND "${COMPILER}" -O2 ${ARGN} -o is_debug is_debug.bas
	                 WORKING_DIRECTORY "${WORK_DIR}" COMMAND_ERROR_IS_FATAL ANY )
	execute_process( COMMAND "${WORK_DIR}/is_debug" OUTPUT_VARIABLE output COMMAND_ERROR_IS_FATAL ANY )
	string( STRIP "${output}" output )
	if( NOT output STREQUAL wanted )
		message( FATAL_ERROR "With '${ARGN}', expected is_debug to be ${wanted}, got ${output}" )
	endif()
endfunction()
check_is_debug( false )
check_is_debug( true -fhardened )
check_is_debug( false -fhardened --no-check-std-post )
check_is_debug( true -fno-hardened -fhardened )

# No implicit zero fill before an opaque producer that promises a full write.
execute_process( COMMAND "${COMPILER}" --emit-llvm -O3 -o promise.ll "${CMAKE_CURRENT_LIST_DIR}/driver/will_write_promise.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "will_write_promise.bas failed: ${errors}" )
endif()
expect_in( promise.ll "@Produce(" )
file( READ "${WORK_DIR}/promise.ll" content )
if( content MATCHES "@calloc|@llvm.memset|store i64 0," )
	message( FATAL_ERROR "The promised range is still zero initialized" )
endif()

# A loop that may never end is not taken to reach the violation after it
execute_process( COMMAND "${COMPILER}" --emit-llvm -O2 -o endless.ll "${CMAKE_CURRENT_LIST_DIR}/driver/endless.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 OR NOT errors STREQUAL "" )
	message( FATAL_ERROR "endless.bas should compile without a warning:\n${errors}" )
endif()

# An empty object is in the function's name but is not passed: no parameter
# for an empty argument, self or result.  One with a destructor is passed
set( programs_dir "${CMAKE_CURRENT_LIST_DIR}/programs/core" )
execute_process( COMMAND "${COMPILER}" --emit-llvm -O0 -o empty.ll "${programs_dir}/empty_objects.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "empty_objects.bas did not compile:\n${errors}" )
endif()
expect_in( empty.ll "define internal fastcc noundef i64 @\"Apply(function Square,Int64)\"(i64 noundef %value)" )
expect_in( empty.ll "define internal fastcc noundef i64 @\"Apply(lambda at line 37,Int64)\"(i64 noundef %value)" )
expect_in( empty.ll "define internal fastcc noundef i64 @\"lambda at line 37.()(Int64)\"(i64 noundef %x)" )
expect_in( empty.ll "define internal fastcc void @\"MakeTag()\"()" )
expect_in( empty.ll "define internal fastcc void @\"Tag.Name()\"(ptr noalias noundef nonnull writable align 8 dereferenceable(32) %result)" )
expect_match( empty.ll "define internal fastcc noundef i64 @\"Keep\\(Noisy\\)\"\\(ptr noalias noundef nonnull (readonly )?align 1 %_\\)" )

# Small, trivially copyable classes (up to 2 registers) are passed by value
# when read-only and for non-mutating self.  Multi-field small classes are
# packed into integer registers; larger classes, MUTABLE parameters, mutating
# methods, and classes with destructors stay by pointer
execute_process( COMMAND "${COMPILER}" --emit-llvm -O0 -o register_objects.ll "${programs_dir}/register_objects.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "register_objects.bas did not compile:\n${errors}" )
endif()
expect_in( register_objects.ll "define internal fastcc noundef i64 @\"Wrap.Get()\"(%class.Wrap %self)" )
expect_in( register_objects.ll "define internal fastcc void @\"Wrap.Set(Int64)\"(ptr noundef nonnull align 8 dereferenceable(8) %self, i64 noundef %v)" )
expect_in( register_objects.ll "define internal fastcc noundef i64 @\"Point.Sum()\"(%class.Point %self)" )
expect_in( register_objects.ll "define internal fastcc void @\"Point.AddTo(Point)\"(%class.Point %self, ptr noundef nonnull writable align 8 dereferenceable(16) %target)" )
expect_in( register_objects.ll "define internal fastcc noundef i64 @\"ReadWrap(Wrap)\"(%class.Wrap %w)" )
expect_in( register_objects.ll "define internal fastcc void @\"AddInto(Point,Point)\"(%class.Point %src, ptr noundef nonnull writable align 8 dereferenceable(16) %dst)" )
expect_in( register_objects.ll "define internal fastcc noundef i64 @\"SumColor(Color)\"(i32 %c)" )
expect_match( register_objects.ll "define internal fastcc noundef i64 @\"SumBig\\(Big\\)\"\\(ptr noalias noundef nonnull (readonly )?align 8 dereferenceable\\(24\\) %b\\)" )
expect_match( register_objects.ll "define internal fastcc noundef i64 @\"ReadGuard\\(Guard\\)\"\\(ptr noalias noundef nonnull (readonly )?align 8 dereferenceable\\(8\\) %g\\)" )
file( READ "${WORK_DIR}/register_objects.ll" register_objects_ir )
if( register_objects_ir MATCHES "call( fastcc)? void @\"Point\\.\\$copy\"" )
	message( FATAL_ERROR "Aliased Point call should not emit a Point.$copy call" )
endif()

# A small class with a custom copy constructor (or containing one) stays by
# pointer and uses its copy constructor when aliased
execute_process( COMMAND "${COMPILER}" --emit-llvm -O0 -o custom_copy.ll "${programs_dir}/custom_copy_constructor.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "custom_copy_constructor.bas did not compile:\n${errors}" )
endif()
expect_match( custom_copy.ll "define internal fastcc noundef i64 @\"ReadTag\\(Tracked\\)\"\\(ptr noalias noundef nonnull (readonly )?align 8 dereferenceable\\(16\\) %t\\)" )
expect_match( custom_copy.ll "define internal fastcc noundef i64 @\"ReadHolder\\(Holder\\)\"\\(ptr noalias noundef nonnull (readonly )?align 8 dereferenceable\\(16\\) %h\\)" )
expect_match( custom_copy.ll "define internal fastcc noundef i64 @\"BumpAndRead\\(Tracked,Tracked\\)\"\\(ptr noalias noundef nonnull (readonly )?align 8 dereferenceable\\(16\\) %src, ptr noundef nonnull writable align 8 dereferenceable\\(16\\) %dst\\)" )
expect_in( custom_copy.ll "call fastcc void @\"Tracked.$copy\"" )
# Cold returning helpers use preserve_mostcc on x86-64/AArch64; main stays C ABI;
# allocator declarations carry alloc-family/allockind/allocsize attributes
expect_in( custom_copy.ll "define internal preserve_mostcc ptr @\"Char8[].$grow\"" )
# What reports a violation never returns, so it saves its callers nothing
expect_in( custom_copy.ll "define internal fastcc void @basically.violation" )
expect_in( custom_copy.ll "define i32 @main(" )
expect_in( custom_copy.ll "declare noalias ptr @malloc(i64)" )
expect_in( custom_copy.ll "declare void @free(ptr allocptr)" )
expect_in( custom_copy.ll "declare noalias ptr @aligned_alloc(i64 allocalign, i64)" )
expect_in( custom_copy.ll "allockind(\"alloc,uninitialized\")" )
expect_in( custom_copy.ll "allockind(\"free\")" )
expect_in( custom_copy.ll "\"alloc-family\"=\"malloc\"" )

# With -g, -S puts each source line before its instructions as a comment.
# Without -g there are no lines to show
compile( -S -g -o source.s )
expect_in( source.s "# hello_world.bas:4: std.io.println( \"Hello, World!\" )" )
compile( -S -g --target=aarch64-linux-gnu -o source_arm.s )
expect_in( source_arm.s "// hello_world.bas:4: std.io.println( \"Hello, World!\" )" )

# x86 assembly in either syntax, AT&T by default
compile( -S -g -O2 --target=x86_64-linux-gnu -o default_syntax.s )
compile( -S -g -O2 --target=x86_64-linux-gnu -fasm=att -o att.s )
compile( -S -g -O2 --target=x86_64-linux-gnu -fasm=intel -o intel.s )
file( READ "${WORK_DIR}/default_syntax.s" default_syntax )
file( READ "${WORK_DIR}/att.s" att )
if( NOT default_syntax STREQUAL att )
	message( FATAL_ERROR "The default is not the same as -fasm=att" )
endif()
expect_in( att.s "%rsp" )
expect_in( intel.s ".intel_syntax noprefix" )
expect_in( intel.s "# hello_world.bas:3: function Main( ) as Int32" )
file( READ "${WORK_DIR}/intel.s" intel )
if( intel MATCHES "%rsp" )
	message( FATAL_ERROR "-fasm=intel wrote AT&T syntax" )
endif()
# The template of an ASM statement is AT&T, whichever is written
file( WRITE "${WORK_DIR}/asm_syntax.bas" "unsafe function Main( args as String[] ) as Int32\n\tvar n = 0 as Int32\n\tasm \"movl $$42, $0\" outputs( n = \"=r\" )\n\treturn n - 42\nendfunction\n" )
execute_process( COMMAND "${COMPILER}" -S -O2 --target=x86_64-linux-gnu -fasm=intel -o asm_syntax.s asm_syntax.bas
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "-fasm=intel failed with an asm statement:\n${errors}" )
endif()
file( READ "${WORK_DIR}/asm_syntax.s" content )
if( NOT content MATCHES "mov[ \t]+e[a-z]+, 42" )
	message( FATAL_ERROR "An asm statement was not written in Intel syntax:\n${content}" )
endif()
foreach( bad "-fasm=masm;-fasm is att or intel, not masm"
             "-fasm=intel;--target=aarch64-linux-gnu;-fasm=intel is only for x86" )
	list( POP_BACK bad expected )
	execute_process( COMMAND "${COMPILER}" -S ${bad} -o bad_syntax.s "${SOURCE}"
	                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
	string( FIND "${errors}" "${expected}" found )
	if( result EQUAL 0 OR found EQUAL -1 )
		message( FATAL_ERROR "${bad} did not report: ${expected}\nIt reported:\n${errors}" )
	endif()
endforeach()

compile( -S -o plain.s )
file( READ "${WORK_DIR}/plain.s" plain )
string( FIND "${plain}" "# hello_world.bas:" found )
if( NOT found EQUAL -1 )
	message( FATAL_ERROR "-S without -g has source comments" )
endif()
string( FIND "${plain}" "%bb.0:" found )
if( NOT found EQUAL -1 )
	message( FATAL_ERROR "-S without -fverbose-asm has verbose assembly comments" )
endif()

# -fverbose-asm adds LLVM's assembly comments; -fno-verbose-asm turns them off
compile( -S -O2 --target=x86_64-linux-gnu -fverbose-asm -o verbose.s )
expect_in( verbose.s "# %bb.0:" )
compile( -S -O2 --target=aarch64-linux-gnu -fverbose-asm -o verbose_arm.s )
expect_in( verbose_arm.s "// %bb.0:" )
compile( -S -g -O2 --target=x86_64-linux-gnu -fverbose-asm -o verbose_debug.s )
expect_in( verbose_debug.s "# %bb.0:" )
expect_in( verbose_debug.s "# hello_world.bas:3: function Main( ) as Int32" )
compile( -S -O2 --target=x86_64-linux-gnu -fverbose-asm -fno-verbose-asm -o no_verbose.s )
file( READ "${WORK_DIR}/no_verbose.s" no_verbose )
string( FIND "${no_verbose}" "# %bb.0:" found )
if( NOT found EQUAL -1 )
	message( FATAL_ERROR "-fno-verbose-asm still has verbose assembly comments" )
endif()

# Main does not look at its arguments, so they are not made, even when debug
# information keeps its parameter for the debugger
compile( -g --emit-llvm -o unused_args.ll )
file( READ "${WORK_DIR}/unused_args.ll" unused_args )
string( FIND "${unused_args}" "Main.$arguments" found )
if( NOT found EQUAL -1 )
	message( FATAL_ERROR "The arguments of a Main that does not use them are made" )
endif()

# Classes by value follow each target's C rules.  AArch64 cannot be run here,
# so its declarations are checked against what clang makes for the same C
get_filename_component( programs "${SOURCE}" DIRECTORY )
execute_process( COMMAND "${COMPILER}" --emit-llvm --target=aarch64-linux-gnu -o by_value_arm.ll
                         "${programs}/ffi_by_value.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Compiling ffi_by_value.bas for AArch64 failed:\n${errors}" )
endif()
foreach( expected "@make_big(ptr sret(%class.Big), i64)" "@sum_big(ptr)"
         "[2 x i64] @make_mixed(i32)" "@sum_mixed([2 x i64])"
         "@sum_floats3([3 x float] alignstack(8), i32)" "[2 x double] @conj([2 x double] alignstack(8))" )
	expect_in( by_value_arm.ll "${expected}" )
endforeach()

# An IF on a constant generates only the branch taken, so a system call
# guarded by the operating system compiles for one without them
file( WRITE "${WORK_DIR}/guarded.bas" "unsafe function Main( args as String[] ) as Int32\n\tif std.target.os = \"linux\" then\n\t\treturn std.sys.syscall( 39 ) as Int32\n\tendif\n\treturn 0\nendfunction\n" )
execute_process( COMMAND "${COMPILER}" -c --target=x86_64-apple-macos -o guarded.o guarded.bas
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "A guarded system call did not compile for macOS:\n${errors}" )
endif()
execute_process( COMMAND "${COMPILER}" -c --target=x86_64-apple-macos -o unguarded.o
                         "${programs}/syscall.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( result EQUAL 0 OR NOT errors MATCHES "std.sys.syscall is not supported for x86_64-apple-macos" )
	message( FATAL_ERROR "A system call compiled for macOS:\n${errors}" )
endif()

# An ASM statement in a branch for another target is not compiled, even
# without optimizing and in a library, so each target's assembly can be in the
# same source
foreach( target aarch64-linux-gnu riscv64-linux-gnu )
	execute_process( COMMAND "${COMPILER}" -c -O0 --target=${target} -o asm_${target}.o
	                         "${programs}/asm.bas"
	                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "asm.bas did not compile for ${target}:\n${errors}" )
	endif()
endforeach()

# Vectors wider than the CPU's registers are split, so the SIMD test gives the
# same output for a generic CPU, at -O0 and -O2.  It also compiles for AArch64
file( STRINGS "${programs}/simd.bas" simd_expected REGEX "^' OUTPUT: " )
list( TRANSFORM simd_expected REPLACE "^' OUTPUT: " "" )
list( JOIN simd_expected "\n" simd_expected )
foreach( level -O0 -O2 )
	execute_process( COMMAND "${COMPILER}" ${level} -march=generic -o simd_generic${level}
	                         "${programs}/simd.bas"
	                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "simd.bas did not compile with -march=generic ${level}:\n${errors}" )
	endif()
	execute_process( COMMAND "${WORK_DIR}/simd_generic${level}" OUTPUT_VARIABLE out RESULT_VARIABLE result )
	string( STRIP "${out}" out )
	if( NOT result EQUAL 0 OR NOT out STREQUAL simd_expected )
		message( FATAL_ERROR "simd.bas with -march=generic ${level} exited with ${result} and printed:\n${out}" )
	endif()
endforeach()
execute_process( COMMAND "${COMPILER}" -c -O2 --target=aarch64-linux-gnu -o simd_arm.o
                         "${programs}/simd.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "simd.bas did not compile for AArch64:\n${errors}" )
endif()

# LLVM intrinsics for another CPU are only compiled when they are used, so
# std.target.has can choose them.  An unguarded one is an error for another
# target, even in a library
foreach( flags "-c;--target=aarch64-linux-gnu;-O0" "-march=generic;-O0" )
	execute_process( COMMAND "${COMPILER}" ${flags} -o intrinsics_out "${programs}/llvm_intrinsics.bas"
	                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "llvm_intrinsics.bas did not compile with ${flags}:\n${errors}" )
	endif()
endforeach()
execute_process( COMMAND "${WORK_DIR}/intrinsics_out" OUTPUT_VARIABLE out RESULT_VARIABLE result )
if( NOT result EQUAL 0 OR NOT out MATCHES "\\(7, 6, 5, 4, 3, 2, 1, 0\\)" )
	message( FATAL_ERROR "llvm_intrinsics.bas for a generic CPU exited with ${result} and printed:\n${out}" )
endif()
file( WRITE "${WORK_DIR}/unguarded.bas"
      "declare function F intrinsic \"llvm.x86.avx2.permd\" ( v as std.simd.Int32x8, o as std.simd.Int32x8 ) as std.simd.Int32x8\n"
      "unsafe function G( ) as Int32\n\treturn F( std.simd.Int32x8( 1 ), std.simd.Int32x8( 0 ) )[0]\nendfunction\n" )
execute_process( COMMAND "${COMPILER}" -c --target=aarch64-linux-gnu -o unguarded_intrinsic.o unguarded.bas
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( result EQUAL 0 OR NOT errors MATCHES "is for x86 CPUs, not aarch64" )
	message( FATAL_ERROR "An unguarded x86 intrinsic compiled for AArch64:\n${errors}" )
endif()

# Errors say where they are, show the line, and mark the column when it is
# known.  The compiler exits with 1
function( expect_error name source expected )
	file( WRITE "${WORK_DIR}/${name}" "${source}" )
	execute_process( COMMAND "${COMPILER}" -o ${name}.out ${name}
	                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
	if( NOT result EQUAL 1 )
		message( FATAL_ERROR "${name} exited with ${result}, not 1:\n${errors}" )
	endif()
	if( errors MATCHES "terminate called" )
		message( FATAL_ERROR "${name} crashed:\n${errors}" )
	endif()
	string( FIND "${errors}" "${expected}" found )
	if( found EQUAL -1 )
		message( FATAL_ERROR "${name} did not report:\n${expected}\nIt reported:\n${errors}" )
	endif()
endfunction()
# MACROs expand nested calls even with the optimizer disabled.
execute_process( COMMAND "${COMPILER}" --emit-llvm -O0 -fno-inline -o macro_function.ll
								 "${CMAKE_CURRENT_LIST_DIR}/programs/core/macro_function.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Could not compile macro_function.bas" )
endif()
expect_in( macro_function.ll "@\"bump(" )
file( READ "${WORK_DIR}/macro_function.ll" content )
if( content MATCHES "@\"(square|twice_square|adjust|replace_text)[(]" )
	message( FATAL_ERROR "A macro remains in the IR" )
endif()

execute_process( COMMAND "${COMPILER}" --emit-llvm -O0 -fno-inline -o macro.ll
								 "${CMAKE_CURRENT_LIST_DIR}/programs/core/macro.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Could not compile macro.bas" )
endif()
expect_in( macro.ll "@\"apply(" )
file( READ "${WORK_DIR}/macro.ll" content )
if( content MATCHES "@\"(square[(]|lambda at line [0-9]+[.][(][)])" )
	message( FATAL_ERROR "A macro remains callable in the IR" )
endif()

# Dispatch tables lower to indirectbr jump tables and expand all macro handlers.
execute_process( COMMAND "${COMPILER}" --emit-llvm -O2 -o dispatch_table.ll
								 "${CMAKE_CURRENT_LIST_DIR}/programs/core/dispatch_table.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Could not compile dispatch_table.bas" )
endif()
expect_in( dispatch_table.ll "indirectbr ptr" )
expect_in( dispatch_table.ll "blockaddress(" )
file( READ "${WORK_DIR}/dispatch_table.ll" content )
if( content MATCHES "@\"lambda at line [0-9]+[.][(][)]" )
	message( FATAL_ERROR "A dispatch table macro handler remains callable in the IR" )
endif()

# Contracts keep a real check on one side and a bare unreachable on the other.
foreach( level IN ITEMS 0 2 )
	execute_process( COMMAND "${COMPILER}" --emit-llvm -O${level} -fno-inline -o contracts.ll
									 "${CMAKE_CURRENT_LIST_DIR}/programs/core/contracts_guard.bas"
	                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "Could not compile contracts_guard.bas" )
	endif()
	expect_in( contracts.ll "post( Result <> 0 ) failed in Checked" )
	file( READ "${WORK_DIR}/contracts.ll" content )
	if( level EQUAL 0 )
		expect_in( contracts.ll "pre( d <> 0 ) failed in Checked" )
		expect_in( contracts.ll "contract.unreachable:" )
		if( content MATCHES "llvm.assume" )
			message( FATAL_ERROR "Contracts should lower to conditional unreachable" )
		endif()
	else()
		expect_in( contracts.ll "@\"Checked(" )
		if( content MATCHES "Pre\\( d <> 0 \\) failed in Checked|-12345" )
			message( FATAL_ERROR "Redundant caller checks survived optimization" )
		endif()
	endif()
endforeach()

# Array range checks lifted via Pre (including multidimensional size(dim) and
# prelude array helpers) fold away in guarded callers and inside callees at -O2.
foreach( level IN ITEMS 0 2 )
	execute_process( COMMAND "${COMPILER}" --emit-llvm -O${level} -fno-inline -o contracts_array_range.ll
									 "${CMAKE_CURRENT_LIST_DIR}/programs/core/contracts_array_range.bas"
	                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "Could not compile contracts_array_range.bas" )
	endif()
	file( READ "${WORK_DIR}/contracts_array_range.ll" content )
	if( level EQUAL 0 )
		expect_in( contracts_array_range.ll "row %lld out of range for size %lld" )
		expect_in( contracts_array_range.ll "col %lld out of range for size %lld" )
		expect_in( contracts_array_range.ll "index %lld out of range for size %lld" )
		expect_in( contracts_array_range.ll "start %lld out of range for size %lld" )
	else()
		expect_in( contracts_array_range.ll "@\"MatrixAt(" )
		if( content MATCHES "row %lld out of range|col %lld out of range|index %lld out of range|start %lld out of range" )
			message( FATAL_ERROR "Redundant array contract range checks survived optimization" )
		endif()
	endif()
endforeach()

# Operator [] / []= contracts lift bounds checks into guarded callers at -O2.
foreach( level IN ITEMS 0 2 )
	execute_process( COMMAND "${COMPILER}" --emit-llvm -O${level} -fno-inline -o contracts_operators.ll
									 "${CMAKE_CURRENT_LIST_DIR}/programs/core/contracts_operators.bas"
	                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "Could not compile contracts_operators.bas" )
	endif()
	file( READ "${WORK_DIR}/contracts_operators.ll" content )
	if( level EQUAL 0 )
		expect_in( contracts_operators.ll "ring index %lld out of range for size %lld" )
	else()
		expect_in( contracts_operators.ll "@\"Ring.[](Int64)\"" )
		if( content MATCHES "ring index %lld out of range" )
			message( FATAL_ERROR "Redundant operator contract checks survived optimization" )
		endif()
	endif()
endforeach()

# Single-return read-only member methods (e.g. Post( size() = requested_size ))
# inline-expand in contracts and eliminate downstream bounds checks at -O2.
foreach( level IN ITEMS 0 2 )
	execute_process( COMMAND "${COMPILER}" --emit-llvm -O${level} -fno-inline -o contracts_member_method.ll
									 "${CMAKE_CURRENT_LIST_DIR}/programs/core/contracts_member_method.bas"
	                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "Could not compile contracts_member_method.bas" )
	endif()
	file( READ "${WORK_DIR}/contracts_member_method.ll" content )
	if( level EQUAL 0 )
		expect_in( contracts_member_method.ll "buffer index %lld out of range for size %lld" )
	else()
		expect_in( contracts_member_method.ll "@\"Buffer.resize(Int64)\"" )
		expect_in( contracts_member_method.ll "@\"Buffer.[](Int64)\"" )
		if( content MATCHES "buffer index %lld out of range" )
			message( FATAL_ERROR "Redundant getter-based contract checks survived optimization" )
		endif()
	endif()
endforeach()

# Constructor Pre/Post, pure free functions, Optional, and Bitset contracts
# eliminate redundant bounds/presence checks at -O2 -fno-inline.
foreach( level IN ITEMS 0 2 )
	execute_process( COMMAND "${COMPILER}" --emit-llvm -O${level} -fno-inline -o contracts_constructor.ll
									 "${CMAKE_CURRENT_LIST_DIR}/programs/core/contracts_constructor.bas"
	                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "Could not compile contracts_constructor.bas" )
	endif()
	file( READ "${WORK_DIR}/contracts_constructor.ll" content )
	if( level EQUAL 0 )
		expect_in( contracts_constructor.ll "fixed index %lld out of range for size %lld" )
		expect_in( contracts_constructor.ll "bits out of range" )
		expect_in( contracts_constructor.ll "no value" )
	else()
		expect_in( contracts_constructor.ll "@\"FixedBuffer.FixedBuffer(Int64)\"" )
		expect_in( contracts_constructor.ll "@\"FixedBuffer.[](Int64)\"" )
		if( content MATCHES "fixed index %lld out of range|bits out of range|no value" )
			message( FATAL_ERROR "Redundant constructor/stdlib contract checks survived optimization" )
		endif()
	endif()
endforeach()

# General pure functions in contracts run only on the check side (never duplicated
# on callee entry), while Tier-1 std.Box contracts eliminate redundant checks.
foreach( level IN ITEMS 0 2 )
	execute_process( COMMAND "${COMPILER}" --emit-llvm -O${level} -fno-inline -o contracts_functions.ll
									 "${CMAKE_CURRENT_LIST_DIR}/programs/core/contracts_functions.bas"
	                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "Could not compile contracts_functions.bas" )
	endif()
	file( READ "${WORK_DIR}/contracts_functions.ll" content )
	string( REGEX MATCH "define[^\n]*@\"BinaryContains\\([^\n]*\n([^}]*)}" binary_def "${content}" )
	if( NOT binary_def )
		message( FATAL_ERROR "BinaryContains definition missing in contracts_functions.ll" )
	endif()
	if( binary_def MATCHES "IsSorted" )
		message( FATAL_ERROR "Tier-2 pre(IsSorted) was unexpectedly emitted inside BinaryContains" )
	endif()
	if( level EQUAL 0 )
		expect_in( contracts_functions.ll "array must be sorted" )
		expect_in( contracts_functions.ll "no value" )
	else()
		if( content MATCHES "no value" )
			message( FATAL_ERROR "Redundant std.Box contract check survived optimization" )
		endif()
	endif()
endforeach()

# old() in Post, Array.resize post-assumption, and std.read_as/write_as caller
# lifting eliminate redundant bounds checks at -O2 -fno-inline.
foreach( level IN ITEMS 0 2 )
	execute_process( COMMAND "${COMPILER}" --emit-llvm -O${level} -fno-inline -o contracts_old.ll
									 "${CMAKE_CURRENT_LIST_DIR}/programs/core/contracts_old.bas"
	                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "Could not compile contracts_old.bas" )
	endif()
	file( READ "${WORK_DIR}/contracts_old.ll" content )
	if( level EQUAL 0 )
		expect_in( contracts_old.ll "pushbuf index %lld out of range for size %lld" )
		expect_in( contracts_old.ll "bytes from index %lld out of range for size %lld" )
	else()
		expect_in( contracts_old.ll "@\"PushBuffer.push(Int32)\"" )
		if( content MATCHES "pushbuf index %lld out of range|bytes from index %lld out of range" )
			message( FATAL_ERROR "Redundant old()/resize/read_as checks survived optimization" )
		endif()
	endif()
endforeach()

# A call from outside a class reaches a method through a function which, when
# optimizing, assumes the class Invariant(), eliminating internal array bounds
# checks in BoundedList.last() even with -fno-inline.  With -O0 it checks it
execute_process( COMMAND "${COMPILER}" --emit-llvm -O2 -fno-inline -o contracts_invariant.ll
								 "${CMAKE_CURRENT_LIST_DIR}/programs/core/contracts_invariant.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Could not compile contracts_invariant.bas" )
endif()
file( READ "${WORK_DIR}/contracts_invariant.ll" content )
string( REGEX MATCH "define[^\n]*@\"BoundedList\\.last\\(\\)\"[^\n]*\n([^}]*)}" last_def "${content}" )
if( NOT last_def )
	message( FATAL_ERROR "BoundedList.last definition missing in contracts_invariant.ll" )
endif()
if( last_def MATCHES "basically\\.violation" )
	message( FATAL_ERROR "Redundant bounds check survived inside BoundedList.last despite Invariant" )
endif()
execute_process( COMMAND "${COMPILER}" --emit-llvm -O0 -o contracts_invariant_checked.ll
								 "${CMAKE_CURRENT_LIST_DIR}/programs/core/contracts_invariant.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Could not compile contracts_invariant.bas at -O0" )
endif()
file( READ "${WORK_DIR}/contracts_invariant_checked.ll" content )
string( REGEX MATCH "define[^\n]*@\"BoundedList\\.last\\(\\)\"[^\n]*\n([^}]*)}" last_def "${content}" )
if( NOT last_def MATCHES "\ninvariant:" )
	message( FATAL_ERROR "BoundedList.last does not check the invariant on entry at -O0:\n${last_def}" )
endif()

# --check-std-post / --no-check-std-post controls callee-side Post checks in
# prelude/std functions (default: checked at -O0, assumed-only at -O1+).
execute_process( COMMAND "${COMPILER}" --emit-llvm -O2 -fno-inline -o std_post_default.ll
								 "${CMAKE_CURRENT_LIST_DIR}/programs/core/contracts_string.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Could not compile contracts_string.bas at -O2" )
endif()
file( READ "${WORK_DIR}/std_post_default.ll" content )
if( content MATCHES "Post\\( Result = -1 or \\( Result >= start and Result < size \\) \\) failed in __FindUnit" )
	message( FATAL_ERROR "Stdlib callee Post check should be omitted by default at -O2" )
endif()

execute_process( COMMAND "${COMPILER}" --emit-llvm -O2 -fno-inline --check-std-post -o std_post_checked.ll
								 "${CMAKE_CURRENT_LIST_DIR}/programs/core/contracts_string.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Could not compile contracts_string.bas at -O2 --check-std-post" )
endif()
file( READ "${WORK_DIR}/std_post_checked.ll" content )
expect_in( std_post_checked.ll "post( Result = -1 or ( Result >= start and Result < size ) ) failed in __FindUnit" )

execute_process( COMMAND "${COMPILER}" --emit-llvm -O0 --no-check-std-post -o std_post_disabled.ll
								 "${CMAKE_CURRENT_LIST_DIR}/programs/core/contracts_string.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Could not compile contracts_string.bas at -O0 --no-check-std-post" )
endif()
file( READ "${WORK_DIR}/std_post_disabled.ll" content )
if( content MATCHES "Post\\( Result = -1 or \\( Result >= start and Result < size \\) \\) failed in __FindUnit" )
	message( FATAL_ERROR "Stdlib callee Post check should be omitted with --no-check-std-post" )
endif()

# std.assert: checks in debug (-O0 / --check-std-post) and skips evaluating
# condition and message otherwise; std.ensure always checks.
file( WRITE "${WORK_DIR}/assert_side_effect.bas" [=[
function Foo( ) as Int32
	std.io.println( "FOO_CALLED" )
	return 51
endfunction

function Msg( ) as String
	std.io.println( "MSG_CALLED" )
	return "bad foo"
endfunction

function Main( ) as Int32
	std.assert( Foo( ) = 52, Msg( ) )
	return 0
endfunction
]=] )

# At -O0: Foo() is called, condition is false, Msg() is called, traps with assert failure
execute_process( COMMAND "${COMPILER}" -O0 -o "${WORK_DIR}/assert_o0" "${WORK_DIR}/assert_side_effect.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Could not compile assert_side_effect.bas at -O0" )
endif()
execute_process( COMMAND "${WORK_DIR}/assert_o0"
                 RESULT_VARIABLE run_result OUTPUT_VARIABLE run_out ERROR_VARIABLE run_err )
if( run_result EQUAL 0 )
	message( FATAL_ERROR "assert_side_effect should trap at -O0" )
endif()
if( NOT run_out MATCHES "FOO_CALLED" OR NOT run_out MATCHES "MSG_CALLED" )
	message( FATAL_ERROR "assert_side_effect should evaluate condition and message at -O0, got stdout: ${run_out}" )
endif()
if( NOT run_err MATCHES "assert failure: Foo\\( \\) = 52: bad foo in Main" )
	message( FATAL_ERROR "Unexpected stderr from assert_o0: ${run_err}" )
endif()

# At -O2: neither Foo() nor Msg() is evaluated, program exits 0 with empty output
execute_process( COMMAND "${COMPILER}" -O2 -o "${WORK_DIR}/assert_o2" "${WORK_DIR}/assert_side_effect.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Could not compile assert_side_effect.bas at -O2" )
endif()
execute_process( COMMAND "${WORK_DIR}/assert_o2"
                 RESULT_VARIABLE run_result OUTPUT_VARIABLE run_out ERROR_VARIABLE run_err )
if( NOT run_result EQUAL 0 )
	message( FATAL_ERROR "assert_side_effect should not trap at -O2, got ${run_result}, stderr: ${run_err}" )
endif()
if( NOT run_out STREQUAL "" )
	message( FATAL_ERROR "assert_side_effect evaluated condition or message at -O2: ${run_out}" )
endif()

# At -O0 --no-check-std-post: skipped just like -O2
execute_process( COMMAND "${COMPILER}" -O0 --no-check-std-post -o "${WORK_DIR}/assert_o0_off"
                         "${WORK_DIR}/assert_side_effect.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Could not compile assert_side_effect.bas at -O0 --no-check-std-post" )
endif()
execute_process( COMMAND "${WORK_DIR}/assert_o0_off"
                 RESULT_VARIABLE run_result OUTPUT_VARIABLE run_out ERROR_VARIABLE run_err )
if( NOT run_result EQUAL 0 OR NOT run_out STREQUAL "" )
	message( FATAL_ERROR "assert_side_effect should be skipped with --no-check-std-post, got ${run_result}, out: ${run_out}" )
endif()

# At -O2 --check-std-post: checked and traps
execute_process( COMMAND "${COMPILER}" -O2 --check-std-post -o "${WORK_DIR}/assert_o2_on"
                         "${WORK_DIR}/assert_side_effect.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Could not compile assert_side_effect.bas at -O2 --check-std-post" )
endif()
execute_process( COMMAND "${WORK_DIR}/assert_o2_on"
                 RESULT_VARIABLE run_result OUTPUT_VARIABLE run_out ERROR_VARIABLE run_err )
if( run_result EQUAL 0 )
	message( FATAL_ERROR "assert_side_effect should trap at -O2 --check-std-post" )
endif()
if( NOT run_err MATCHES "assert failure: Foo\\( \\) = 52: bad foo in Main" )
	message( FATAL_ERROR "Unexpected stderr from assert_o2_on: ${run_err}" )
endif()

# std.assert without message at -O0
file( WRITE "${WORK_DIR}/assert_no_msg.bas" [=[
function Main( args as String[] ) as Int32
	var x = ( args.size( ) as Int32 ) - 1
	std.assert( x > 0 )
	return 0
endfunction
]=] )
execute_process( COMMAND "${COMPILER}" -O0 -o "${WORK_DIR}/assert_no_msg" "${WORK_DIR}/assert_no_msg.bas"
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Could not compile assert_no_msg.bas at -O0" )
endif()
execute_process( COMMAND "${WORK_DIR}/assert_no_msg"
                 RESULT_VARIABLE run_result ERROR_VARIABLE run_err )
if( run_result EQUAL 0 )
	message( FATAL_ERROR "assert_no_msg should trap at -O0" )
endif()
if( NOT run_err MATCHES "assert failure: x > 0 in Main" )
	message( FATAL_ERROR "Unexpected stderr from assert_no_msg: ${run_err}" )
endif()

expect_error( recursive_macro.bas [=[
macro recurse( x as Int32 ) as Int32
	if x = 0 then
		return 0
	endif
	return recurse( x - 1 )
endmacro
function Main( args as String[] ) as Int32
	return recurse( args.size( ) as Int32 )
endfunction
]=] "Recursive macro" )

expect_error( macro_cycle.bas [=[
macro first( x as Int32 ) as Int32
	return second( x )
endmacro

macro second( x as Int32 ) as Int32
	return first( x )
endmacro

function Main( args as String[] ) as Int32
	return first( args.size( ) as Int32 )
endfunction
]=] "Recursive macro" )
expect_error( macro_end.bas "macro one( ) as Int32\n\treturn 1\nendfunction\n" "Expected endmacro" )
expect_error( function_end.bas "function one( ) as Int32\n\treturn 1\nendmacro\n" "Expected endfunction" )

expect_error( undeclared.bas
              "function Main( args as String[] ) as Int32\n\tvar total = 0\n\treturn count\nendfunction\n"
							"undeclared.bas:3:9: error: In function Main: count is not declared\n 3 | \treturn count\n   | \t       ^\n" )
expect_error( parse_error.bas
              "function Main( args as String[] ) as Int32\n\tvar x = 1 +\n\treturn 0\nendfunction\n"
              "parse_error.bas:2:13: error: Unexpected token in expression\n 2 | \tvar x = 1 +\n   | \t           ^\n" )
expect_error( unended.bas
							"function Main( args as String[] ) as Int32\n\tif true then\n\t\treturn 0\nendfunction\n"
              "unended.bas:4:1: error: endfunction does not end the block that starts on line 2, which needs else, elseif or endif first" )
expect_error( open_block.bas
              "function Main( args as String[] ) as Int32\n\tloop\n\t\treturn 0\n"
              "open_block.bas:2: error: This block is not ended: the file ends before its endloop\n 2 | \tloop\n" )

# -o - writes to standard output
compile( --emit-llvm -o - )
string( FIND "${compile_output}" "target triple" found )
if( found EQUAL -1 )
	message( FATAL_ERROR "--emit-llvm -o - did not write IR" )
endif()

# Other targets and CPUs
compile( -S -O2 --target=aarch64-linux-gnu -o arm.s )
expect_in( arm.s "bl	writev" )
compile( -S -O2 --target=riscv64-linux-gnu -o riscv.s )
expect_in( riscv.s "writev" )
compile( -O3 -march=native -o native )
execute_process( COMMAND "${WORK_DIR}/native" RESULT_VARIABLE result OUTPUT_QUIET )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "-march=native gave a program that exited with ${result}" )
endif()

# The default is this machine's CPU, unless the CPU is unknown.  generic and
# other targets do not use it
compile( -S -O2 -o default.s )
compile( -S -O2 -march=native -o native.s )
compile( -S -O2 -march=generic -o generic.s )
file( READ "${WORK_DIR}/default.s" default_asm )
file( READ "${WORK_DIR}/native.s" native_asm )
if( NOT default_asm STREQUAL native_asm )
	message( FATAL_ERROR "The default CPU is not -march=native" )
endif()

# Linker arguments are passed on, and ignored when nothing is linked
execute_process( COMMAND "${COMPILER}" -L. -L./lib -Wl,-rpath,. -Wl,-rpath,./lib -lm -l m
                         -Xlinker -rpath -Xlinker ./other -o linked "${SOURCE}"
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Linking with linker arguments failed:\n${errors}" )
endif()
compile( -S -Wl,-rpath,. -lno_such_library -o unlinked.s )
execute_process( COMMAND "${COMPILER}" -lno_such_library -o unlinkable "${SOURCE}"
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( result EQUAL 0 OR NOT errors MATCHES "no_such_library" )
	message( FATAL_ERROR "-l was not passed to the linker:\n${errors}" )
endif()

# utf8proc is in the program, unless it is asked to use the shared one.  Tasks
# are Basically code, so they need no library
find_program( READELF readelf )
file( WRITE "${WORK_DIR}/runtime.bas" "import std.task\n\nfunction Main( args as String[] ) as Int32\n\tvar text = std.task.wait( std.task.run( function( ) std.format( \"é {}\", 1.5 ) ) )\n\tif text.size( ) = 5 then\n\t\treturn 0\n\tendif\n\treturn 1\nendfunction\n" )
foreach( mode static shared )
	set( option )
	if( mode STREQUAL "shared" )
		set( option --shared-runtime )
	endif()
	execute_process( COMMAND "${COMPILER}" ${option} -o runtime_${mode} runtime.bas
	                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "basically with ${mode} libraries failed:\n${errors}" )
	endif()
	execute_process( COMMAND "${WORK_DIR}/runtime_${mode}" RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "The program with ${mode} libraries exited with ${result}" )
	endif()
	if( READELF AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" )
		execute_process( COMMAND "${READELF}" -d "${WORK_DIR}/runtime_${mode}" OUTPUT_VARIABLE dynamic )
		if( mode STREQUAL "static" AND dynamic MATCHES "utf8proc|basically|RUNPATH|RPATH" )
			message( FATAL_ERROR "The program needs the compiler's libraries:\n${dynamic}" )
		elseif( mode STREQUAL "shared" AND NOT dynamic MATCHES "libutf8proc" )
			message( FATAL_ERROR "--shared-runtime did not use the shared library:\n${dynamic}" )
		endif()
	endif()
endforeach()

# std.io.out throws when it cannot write
if( EXISTS /dev/full )
	file( WRITE "${WORK_DIR}/full.bas" "function Main( args as String[] ) as Int32\n\tstd.io.out.println( \"text\" )\n\treturn 0\nendfunction\n" )
	execute_process( COMMAND "${COMPILER}" -o full full.bas
	                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
	execute_process( COMMAND "${WORK_DIR}/full" OUTPUT_FILE /dev/full
	                 ERROR_VARIABLE errors RESULT_VARIABLE result )
	if( result EQUAL 0 OR NOT errors MATCHES "Cannot write standard output" )
		message( FATAL_ERROR "Writing to a full device exited with ${result}:\n${errors}" )
	endif()
endif()

# A program in a directory, a library found with -I, and debug information that
# names each file
file( WRITE "${WORK_DIR}/parts/main.bas" "import far\n\nfunction Main( args as String[] ) as Int32\n\treturn helper( ) + far.one( )\nendfunction\n" )
file( WRITE "${WORK_DIR}/parts/helper.bas" "function helper( ) as Int32\n\treturn 41\nendfunction\n" )
file( WRITE "${WORK_DIR}/include/far/far.bas" "namespace far\n\tfunction one( ) as Int32\n\t\treturn 1\n\tendfunction\nendnamespace\n" )
execute_process( COMMAND "${COMPILER}" -I include parts/
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Compiling a directory failed:\n${errors}" )
endif()
# Its name is taken by the directory
execute_process( COMMAND "${WORK_DIR}/parts.out" RESULT_VARIABLE result )
if( NOT result EQUAL 42 )
	message( FATAL_ERROR "The program in a directory exited with ${result}, not 42" )
endif()
execute_process( COMMAND "${COMPILER}" -Iinclude -g --emit-llvm -o parts.ll parts
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
foreach( file "main.bas" "helper.bas" "far.bas" )
	expect_in( parts.ll "filename: \"${file}\"" )
endforeach()
# From inside it, the libraries beside it are found
file( COPY "${WORK_DIR}/include/far" DESTINATION "${WORK_DIR}" )
execute_process( COMMAND "${COMPILER}" .
                 WORKING_DIRECTORY "${WORK_DIR}/parts" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 OR NOT EXISTS "${WORK_DIR}/parts/parts" )
	message( FATAL_ERROR "Compiling the current directory failed:\n${errors}" )
endif()
# A library is checked by compiling it
execute_process( COMMAND "${COMPILER}" -c include/far/far.bas
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Compiling a library failed" )
endif()

# Slices that are only read refer to the array, so nothing is allocated
file( WRITE "${WORK_DIR}/slices.bas" "
declare function getpid lib \"c\" ( ) as Int32

function Total( values as Int64[] ) as Int64
	var total = 0
	foreach v in values.slice( 1 )
		total = total + v
	next
	return total + values.slice( 1, 2 )[0]
endfunction

unsafe function Main( args as String[] ) as Int32
	var values as Int64[const 9]
	values[3] = getpid( ) as Int64
	return Total( values.slice( 2 ).slice( 0, 5 ) ) as Int32
endfunction
" )
execute_process( COMMAND "${COMPILER}" --emit-llvm -O2 slices.bas
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Compiling slices.bas failed" )
endif()
file( READ "${WORK_DIR}/slices.ll" content )
string( FIND "${content}" "@malloc(" found )
if( NOT found EQUAL -1 )
	message( FATAL_ERROR "A slice that is only read allocates" )
endif()

# Member variables that hold nothing take no space
get_filename_component( programs "${CMAKE_CURRENT_LIST_DIR}/programs/core" ABSOLUTE )
execute_process( COMMAND "${COMPILER}" -g --emit-llvm -O0 "${programs}/empty_members.bas" -o members.ll
                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Compiling empty_members.bas failed" )
endif()
foreach( class "Number:64" "Ended:64" "Flag:8" )
	string( REPLACE ":" ";" class "${class}" )
	list( GET class 0 name )
	list( GET class 1 bits )
	file( STRINGS "${WORK_DIR}/members.ll" found REGEX "DICompositeType.*name: \"${name}\".* size: ${bits}[,)]" )
	if( NOT found )
		message( FATAL_ERROR "The class ${name} is not ${bits} bits" )
	endif()
endforeach()

# Mistakes
foreach( bad "-O9" "--target=nonsense-machine" )
	execute_process( COMMAND "${COMPILER}" ${bad} -c "${SOURCE}"
	                 WORKING_DIRECTORY "${WORK_DIR}"
	                 OUTPUT_QUIET ERROR_QUIET
	                 RESULT_VARIABLE result )
	if( result EQUAL 0 )
		message( FATAL_ERROR "basically ${bad} should fail" )
	endif()
endforeach()

# Whether arithmetic that overflows stops the program or wraps: by the
# optimization level, unless an option says, of which the last counts
file( WRITE "${WORK_DIR}/overflow.bas" [=[
function Main( args as String[] ) as Int32
	var n = Int32.Max
	std.io.println( n + n )
	return 0
endfunction
]=] )
function( check_overflow expected )
	execute_process( COMMAND "${COMPILER}" ${ARGN} -o overflow overflow.bas
	                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "overflow.bas did not compile with ${ARGN}:\n${errors}" )
	endif()
	execute_process( COMMAND "${WORK_DIR}/overflow" OUTPUT_VARIABLE out ERROR_QUIET RESULT_VARIABLE result )
	if( result EQUAL 0 AND out STREQUAL "-2\n" )
		set( did wrap )
	elseif( NOT result MATCHES "^[0-9]+$" )
		set( did trap )
	else()
		set( did "exit with ${result} after printing '${out}'" )
	endif()
	if( NOT did STREQUAL expected )
		message( FATAL_ERROR "With ${ARGN}, overflow should ${expected}, but it did ${did}" )
	endif()
endfunction()
check_overflow( trap )
# What stopped the program is printed, unless it is told not to
foreach( flag IN ITEMS "" --no-trap-messages )
	execute_process( COMMAND "${COMPILER}" ${flag} -o overflow overflow.bas
	                 WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE result )
	execute_process( COMMAND "${WORK_DIR}/overflow" OUTPUT_QUIET ERROR_VARIABLE errors RESULT_VARIABLE run_result )
	string( FIND "${errors}" "overflow.bas:" found )
	if( NOT result EQUAL 0 OR run_result MATCHES "^[0-9]+$" )
		message( FATAL_ERROR "overflow.bas should stop with '${flag}'" )
	elseif( flag STREQUAL "" AND found EQUAL -1 )
		message( FATAL_ERROR "The overflow should have a message, got: ${errors}" )
	elseif( NOT flag STREQUAL "" AND NOT errors STREQUAL "" )
		message( FATAL_ERROR "With ${flag} there should be no message, got: ${errors}" )
	endif()
endforeach()
check_overflow( trap -O0 -g )
check_overflow( trap -ftrapv -O2 )
check_overflow( trap -fwrapv -ftrapv )
check_overflow( wrap -O1 )
check_overflow( wrap -O2 -g )
check_overflow( wrap -Os )
check_overflow( wrap -fwrapv )
check_overflow( wrap -fno-trapv )
check_overflow( wrap -O2 -ftrapv -fwrapv )

# std.compile.read_file: --embed-dir search paths, absolute paths, and --embed-no-absolute
file( MAKE_DIRECTORY "${WORK_DIR}/embed_a" "${WORK_DIR}/embed_b" )
file( WRITE "${WORK_DIR}/embed_a/first.txt" "from A" )
file( WRITE "${WORK_DIR}/embed_b/second.txt" "from B" )
file( WRITE "${WORK_DIR}/embed_dirs.bas" [=[
function Main( ) as Int32
	std.io.println( std.compile.read_file( String, "first.txt" ) + " / " +
	                std.compile.read_file( String, "second.txt" ) )
	return 0
endfunction
]=] )
execute_process( COMMAND "${COMPILER}" --embed-dir "${WORK_DIR}/embed_a" "--embed-dir=${WORK_DIR}/embed_b"
                 -o embed_dirs embed_dirs.bas
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "embed_dirs.bas failed with --embed-dir:\n${errors}" )
endif()
execute_process( COMMAND "${WORK_DIR}/embed_dirs" OUTPUT_VARIABLE out RESULT_VARIABLE result )
if( NOT result EQUAL 0 OR NOT out STREQUAL "from A / from B\n" )
	message( FATAL_ERROR "embed_dirs printed '${out}' and exited with ${result}" )
endif()

file( WRITE "${WORK_DIR}/embed_abs.bas" "function Main( ) as Int32\n\tstd.io.println( std.compile.read_file( String, \"${WORK_DIR}/embed_a/first.txt\" ) )\n\treturn 0\nendfunction\n" )
execute_process( COMMAND "${COMPILER}" -o embed_abs embed_abs.bas
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "embed_abs.bas should allow absolute path by default:\n${errors}" )
endif()
execute_process( COMMAND "${WORK_DIR}/embed_abs" OUTPUT_VARIABLE out RESULT_VARIABLE result )
if( NOT result EQUAL 0 OR NOT out STREQUAL "from A\n" )
	message( FATAL_ERROR "embed_abs printed '${out}' and exited with ${result}" )
endif()
execute_process( COMMAND "${COMPILER}" --embed-no-absolute -o embed_abs_no embed_abs.bas
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( result EQUAL 0 )
	message( FATAL_ERROR "embed_abs.bas should fail with --embed-no-absolute" )
endif()
string( FIND "${errors}" "--embed-no-absolute" found )
if( found EQUAL -1 )
	message( FATAL_ERROR "Expected --embed-no-absolute error, got:\n${errors}" )
endif()

# --warn-spills: reports register spills in loops (default) or all functions
file( WRITE "${WORK_DIR}/register_spills.bas" [=[
export function SpillLoop( a as View( of Int64[] ), n as Int64 ) as Int64
	var x0 = a[0]
	var x1 = a[1]
	var x2 = a[2]
	var x3 = a[3]
	var x4 = a[4]
	var x5 = a[5]
	var x6 = a[6]
	var x7 = a[7]
	var x8 = a[8]
	var x9 = a[9]
	var x10 = a[10]
	var x11 = a[11]
	var x12 = a[12]
	var x13 = a[13]
	var x14 = a[14]
	var x15 = a[15]
	var x16 = a[16]
	var x17 = a[17]
	var x18 = a[18]
	var x19 = a[19]
	for i = 0 to n
		var v = a[i]
		x0 = x0 * 3 + v
		x1 = x1 + x0
		x2 = x2 * 5 + x1
		x3 = x3 + x2
		x4 = x4 * 7 + x3
		x5 = x5 + x4
		x6 = x6 * 11 + x5
		x7 = x7 + x6
		x8 = x8 * 13 + x7
		x9 = x9 + x8
		x10 = x10 * 17 + x9
		x11 = x11 + x10
		x12 = x12 * 19 + x11
		x13 = x13 + x12
		x14 = x14 * 23 + x13
		x15 = x15 + x14
		x16 = x16 * 29 + x15
		x17 = x17 + x16
		x18 = x18 * 31 + x17
		x19 = x19 + x18
	next
	return x0 + x1 + x2 + x3 + x4 + x5 + x6 + x7 + x8 + x9 + x10 + x11 + x12 + x13 + x14 + x15 + x16 + x17 + x18 + x19
endfunction
]=] )

# Default (--warn-spills == loops): reports loop spills, omits function-wide summary, no DWARF .loc
execute_process( COMMAND "${COMPILER}" -O2 -S --warn-spills -o spills_loops.s register_spills.bas
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "register_spills.bas failed with --warn-spills:\n${errors}" )
endif()
if( NOT errors MATCHES "register_spills\\.bas:[0-9]+: warning: .*in loop \\(in function 'SpillLoop'\\)" )
	message( FATAL_ERROR "Expected loop spill warning for SpillLoop, got:\n${errors}" )
endif()
if( errors MATCHES "register_spills\\.bas:1: warning: .*in function 'SpillLoop'" )
	message( FATAL_ERROR "--warn-spills (loops) should not emit function-wide spill warning:\n${errors}" )
endif()
file( READ "${WORK_DIR}/spills_loops.s" spills_asm )
if( spills_asm MATCHES "\t\\.loc " )
	message( FATAL_ERROR "--warn-spills without -g should not emit .loc directives" )
endif()

# --warn-spills=all: reports both loop and function-wide spills
execute_process( COMMAND "${COMPILER}" -O2 -S --warn-spills=all -o spills_all.s register_spills.bas
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "register_spills.bas failed with --warn-spills=all:\n${errors}" )
endif()
if( NOT errors MATCHES "register_spills\\.bas:[0-9]+: warning: .*in loop \\(in function 'SpillLoop'\\)" OR
    NOT errors MATCHES "register_spills\\.bas:1: warning: .*in function 'SpillLoop'" )
	message( FATAL_ERROR "Expected loop and function spill warnings for SpillLoop, got:\n${errors}" )
endif()

# Without --warn-spills: no warnings
execute_process( COMMAND "${COMPILER}" -O2 -S -o spills_none.s register_spills.bas
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 OR NOT errors STREQUAL "" )
	message( FATAL_ERROR "register_spills.bas without --warn-spills should be silent, got:\n${errors}" )
endif()

# -O0 and --emit-llvm warn that --warn-spills has no effect
execute_process( COMMAND "${COMPILER}" -O0 -S --warn-spills -o spills_o0.s register_spills.bas
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 OR NOT errors MATCHES "--warn-spills has no effect at -O0" )
	message( FATAL_ERROR "Expected -O0 warning for --warn-spills, got:\n${errors}" )
endif()
execute_process( COMMAND "${COMPILER}" -O2 --emit-llvm --warn-spills -o spills.ll register_spills.bas
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 OR NOT errors MATCHES "--warn-spills has no effect with --emit-llvm" )
	message( FATAL_ERROR "Expected --emit-llvm warning for --warn-spills, got:\n${errors}" )
endif()

# Invalid --warn-spills value is an error
execute_process( COMMAND "${COMPILER}" -O2 -S --warn-spills=bogus -o spills_bad.s register_spills.bas
                 WORKING_DIRECTORY "${WORK_DIR}" ERROR_VARIABLE errors RESULT_VARIABLE result )
if( result EQUAL 0 OR NOT errors MATCHES "--warn-spills is loops or all, not bogus" )
	message( FATAL_ERROR "Expected error for --warn-spills=bogus, got (rc=${result}):\n${errors}" )
endif()

# -MD writes what the output is made from: the program, the libraries it
# imports, their directories, and the files it embeds, but nothing that is part
# of the compiler.  Spaces are escaped
file( MAKE_DIRECTORY "${WORK_DIR}/deps/my lib" )
file( WRITE "${WORK_DIR}/deps/data.txt" "data" )
file( WRITE "${WORK_DIR}/deps/my lib/part.bas" "namespace Maths\n\nfunction Twice( n as Int32 ) as Int32\n\treturn n * 2\nendfunction\n\nendnamespace\n" )
file( RENAME "${WORK_DIR}/deps/my lib" "${WORK_DIR}/deps/Maths" )
file( WRITE "${WORK_DIR}/deps/main file.bas" [=[
import Maths
import std.bitset

function Main( ) as Int32
	readonly var text = std.compile.read_file( String, "data.txt" )
	std.io.println( "{} {}", Maths.Twice( 1 ), text )
	return 0
endfunction
]=] )

function( compile_deps )
	execute_process( COMMAND "${COMPILER}" ${ARGN} "deps/main file.bas"
	                 WORKING_DIRECTORY "${WORK_DIR}"
	                 ERROR_VARIABLE errors
	                 RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "basically ${ARGN} failed:\n${errors}" )
	endif()
endfunction()

# Beside the output, with its name, for the output
compile_deps( -c -MD -o with_deps.o )
file( READ "${WORK_DIR}/with_deps.d" content )
set( expected "with_deps.o: \\\n  deps/main\\ file.bas \\\n  deps/Maths \\\n  deps/Maths/part.bas \\\n  deps/data.txt\n" )
if( NOT content STREQUAL expected )
	message( FATAL_ERROR "with_deps.d holds '${content}', not '${expected}'" )
endif()

compile_deps( -c -MD -MF named.dep -MT "a target" -o with_deps.o )
expect_in( named.dep "a\\ target: \\" )

# --std-dir reads the prelude and std libraries from a directory, instead of
# those that come with the compiler.  The libraries are the directories of its std
get_filename_component( lib_dir "${SOURCE}/../../../../lib" ABSOLUTE )
file( REMOVE_RECURSE "${WORK_DIR}/own_std" )
file( COPY "${lib_dir}/prelude" "${lib_dir}/std" DESTINATION "${WORK_DIR}/own_std" )
file( WRITE "${WORK_DIR}/own_std/std/bitset/bitset.bas" "not Basically\n" )
file( WRITE "${WORK_DIR}/own_std/std/added/added.bas" "' PROVIDES: std.Added\nnamespace std\n\tclass Added\n\tendclass\nendnamespace\n" )
file( MAKE_DIRECTORY "${WORK_DIR}/no_std/prelude" )
file( WRITE "${WORK_DIR}/uses_bitset.bas" "import std.bitset\n\nfunction Main( ) as Int32\n\treturn 0\nendfunction\n" )
file( WRITE "${WORK_DIR}/uses_added.bas" "import std.added\n\nfunction Main( ) as Int32\n\tvar a = std.Added( )\n\t_ = a\n\treturn 0\nendfunction\n" )
file( WRITE "${WORK_DIR}/forgets_added.bas" "function Main( ) as Int32\n\tvar a = std.Added( )\n\t_ = a\n\treturn 0\nendfunction\n" )

function( compile_std_dir source expected_result expected_error )
	execute_process( COMMAND "${COMPILER}" ${ARGN} -o std_dir_program ${source}
	                 WORKING_DIRECTORY "${WORK_DIR}"
	                 ERROR_VARIABLE errors
	                 RESULT_VARIABLE result )
	if( NOT result EQUAL expected_result OR NOT errors MATCHES "${expected_error}" )
		message( FATAL_ERROR "basically ${ARGN} ${source} exited with ${result}:\n${errors}" )
	endif()
endfunction()

compile_std_dir( uses_bitset.bas 0 "^$" )
compile_std_dir( uses_bitset.bas 1 "own_std/std/bitset/bitset.bas:1" --std-dir own_std )
compile_std_dir( uses_bitset.bas 1 "own_std/std/bitset/bitset.bas:1" --std-dir=own_std )
compile_std_dir( uses_added.bas 0 "^$" --std-dir own_std )
compile_std_dir( uses_added.bas 1 "There is no library std.added" )
compile_std_dir( forgets_added.bas 1 "std.Added is in std.added, which this file does not import" --std-dir own_std )
# A library has the directories in it, whose names it sees, and any of its
# files can say what it provides
file( WRITE "${WORK_DIR}/own_std/std/foo/answer.bas" "namespace std.foo\n\tfunction answer( ) as Int64\n\t\treturn std.foo.extra( ) * 6\n\tendfunction\nendnamespace\n" )
file( WRITE "${WORK_DIR}/own_std/std/foo/sub/extra.bas" "' PROVIDES: std.foo std.Extra\nnamespace std.foo\n\tfunction extra( ) as Int64\n\t\treturn 7\n\tendfunction\nendnamespace\n\nnamespace std\n\tclass Extra\n\tendclass\nendnamespace\n" )
file( WRITE "${WORK_DIR}/uses_folder.bas" "import std.foo\n\nfunction Main( ) as Int32\n\tvar e = std.Extra( )\n\t_ = e\n\tif std.foo.answer( ) = 42 then\n\t\treturn 0\n\tendif\n\treturn 1\nendfunction\n" )
file( WRITE "${WORK_DIR}/forgets_extra.bas" "function Main( ) as Int32\n\tvar e = std.Extra( )\n\t_ = e\n\treturn 0\nendfunction\n" )
compile_std_dir( uses_folder.bas 0 "^$" --std-dir own_std )
execute_process( COMMAND "${WORK_DIR}/std_dir_program" RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "The program that uses a directory library exited with ${result}" )
endif()
compile_std_dir( forgets_extra.bas 1 "std.Extra is in std.foo, which this file does not import" --std-dir own_std )
# A file that is not in a directory is not a library
file( WRITE "${WORK_DIR}/own_std/std/loose.bas" "namespace std.loose\nendnamespace\n" )
file( WRITE "${WORK_DIR}/uses_loose.bas" "import std.loose\n\nfunction Main( ) as Int32\n\treturn 0\nendfunction\n" )
compile_std_dir( uses_loose.bas 1 "There is no library std.loose" --std-dir own_std )
file( WRITE "${WORK_DIR}/own_std/std/foo.impl/a.bas" "namespace std.foo\nendnamespace\n" )
compile_std_dir( uses_folder.bas 1 "cannot have a dot" --std-dir own_std )
file( REMOVE_RECURSE "${WORK_DIR}/own_std/std/foo.impl" )

# The prelude is its .bas files, which can be in folders
file( WRITE "${WORK_DIR}/own_std/prelude/added/more.bas" "namespace std\n\tfunction added_to_prelude( ) as Int64\n\t\treturn 1\n\tendfunction\nendnamespace\n" )
file( WRITE "${WORK_DIR}/uses_prelude.bas" "function Main( ) as Int32\n\t_ = std.added_to_prelude( )\n\treturn 0\nendfunction\n" )
compile_std_dir( uses_prelude.bas 0 "^$" --std-dir own_std )
compile_std_dir( uses_bitset.bas 2 "needs a prelude and a std directory" --std-dir missing )
compile_std_dir( uses_bitset.bas 2 "needs a prelude and a std directory" --std-dir no_std )

# The memory orders of atomics, which running a program cannot show, are those
# asked for
execute_process( COMMAND "${COMPILER}" --emit-llvm -O0 --allow-reserved -o atomics.ll
								 "${CMAKE_CURRENT_LIST_DIR}/programs/core/atomics.bas"
                 WORKING_DIRECTORY "${WORK_DIR}"
                 ERROR_VARIABLE errors
                 RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "atomics did not compile:\n${errors}" )
endif()
expect_match( atomics.ll "load atomic i64, ptr %value acquire" )
expect_match( atomics.ll "store atomic i64 10, ptr %value release" )
expect_match( atomics.ll "atomicrmw add ptr %value, i64 2 monotonic" )
expect_match( atomics.ll "cmpxchg ptr %value, i64 %[0-9]+, i64 20 acq_rel acquire" )
expect_match( atomics.ll "cmpxchg weak ptr %[^,]+, i64 %[0-9]+, i64 300 monotonic monotonic" )

# --check finds the errors of every function, each once, and writes nothing
execute_process( COMMAND "${COMPILER}" --check -o checked
								 "${CMAKE_CURRENT_LIST_DIR}/driver/check_errors.bas"
								 WORKING_DIRECTORY "${WORK_DIR}"
								 ERROR_VARIABLE errors
								 RESULT_VARIABLE result )
if( NOT result EQUAL 1 )
	message( FATAL_ERROR "--check of check_errors.bas gave ${result}:\n${errors}" )
endif()
string( REGEX MATCHALL ": error: In function [A-Za-z]+" found "${errors}" )
list( TRANSFORM found REPLACE ".* " "" )
if( NOT found STREQUAL "Typed;UsesTyped;Broken;IsOk;Second" )
	message( FATAL_ERROR "--check found errors in '${found}':\n${errors}" )
endif()
if( EXISTS "${WORK_DIR}/checked" )
	message( FATAL_ERROR "--check wrote a file" )
endif()

# --check finds the first syntax error of each declaration, and then checks
# nothing
execute_process( COMMAND "${COMPILER}" --check
								 "${CMAKE_CURRENT_LIST_DIR}/driver/check_syntax.bas"
								 WORKING_DIRECTORY "${WORK_DIR}"
								 ERROR_VARIABLE errors
								 RESULT_VARIABLE result )
if( NOT result EQUAL 1 )
	message( FATAL_ERROR "--check of check_syntax.bas gave ${result}:\n${errors}" )
endif()
string( REGEX MATCHALL "check_syntax.bas:[0-9]+:[0-9]+: error:" found "${errors}" )
list( TRANSFORM found REPLACE "^[^:]*:([0-9]+):.*$" "\\1" )
if( NOT found STREQUAL "5;14;24;28;32;37;41;46;47" )
	message( FATAL_ERROR "--check found syntax errors on lines '${found}':\n${errors}" )
endif()

# --check=json writes the same as one JSON document, also when nothing is wrong
function( check_json source expected_result expected_count )
	execute_process( COMMAND "${COMPILER}" --check=json "${source}"
									 WORKING_DIRECTORY "${WORK_DIR}"
									 OUTPUT_VARIABLE out
									 ERROR_VARIABLE errors
									 RESULT_VARIABLE result )
	if( NOT result EQUAL expected_result OR NOT errors STREQUAL "" )
		message( FATAL_ERROR "--check=json of ${source} gave ${result}:\n${errors}" )
	endif()
	string( JSON count LENGTH "${out}" diagnostics )
	if( NOT count EQUAL expected_count )
		message( FATAL_ERROR "--check=json of ${source} wrote:\n${out}" )
	endif()
	set( check_output "${out}" PARENT_SCOPE )
endfunction()
check_json( "${CMAKE_CURRENT_LIST_DIR}/driver/check_syntax.bas" 1 9 )
foreach( member IN ITEMS "line;5" "column;13" "severity;error"
				 "message;Unexpected token in expression" )
	list( GET member 0 name )
	list( GET member 1 value )
	string( JSON found GET "${check_output}" diagnostics 0 "${name}" )
	if( NOT found STREQUAL value )
		message( FATAL_ERROR "--check=json gave ${name} '${found}', not '${value}'" )
	endif()
endforeach()
check_json( "${SOURCE}" 0 0 )

# A type error is at what is wrong, not only on its line.  --stdin-file gives the
# text of a file, which need not be on disk
file( WRITE "${WORK_DIR}/unsaved.in" "function Main( )\n\tvar a = 1 + missing\nendfunction\n" )
file( WRITE "${WORK_DIR}/saved.bas" "function Main( )\nendfunction\n" )
foreach( name IN ITEMS saved.bas never_saved.bas )
	execute_process( COMMAND "${COMPILER}" --check=json "--stdin-file=${name}" ${name}
									 WORKING_DIRECTORY "${WORK_DIR}"
									 INPUT_FILE "${WORK_DIR}/unsaved.in"
									 OUTPUT_VARIABLE out
									 RESULT_VARIABLE result )
	if( NOT result EQUAL 1 )
		message( FATAL_ERROR "--stdin-file=${name} gave ${result}:\n${out}" )
	endif()
	foreach( member IN ITEMS "file;${name}" "line;2" "column;14" )
		list( GET member 0 key )
		list( GET member 1 value )
		string( JSON found GET "${out}" diagnostics 0 ${key} )
		if( NOT found STREQUAL value )
			message( FATAL_ERROR "--stdin-file=${name} gave ${key} '${found}':\n${out}" )
		endif()
	endforeach()
endforeach()

# A file of a library that comes with the compiler is checked as part of it, not
# as a program, and is named as it was given
get_filename_component( std_dir "${SOURCE}/../../../../lib" ABSOLUTE )
foreach( name IN ITEMS prelude/files.bas std/json/reader.bas )
	set( library_file "${std_dir}/${name}" )
	file( READ "${library_file}" text )
	file( WRITE "${WORK_DIR}/library.in" "${text}\nnamespace std.json\n\tfunction __mistake( ) as Int64\n\t\treturn missing\n\tendfunction\nendnamespace\n" )
	execute_process( COMMAND "${COMPILER}" --std-dir "${std_dir}" --check=json "--stdin-file=${library_file}" "${library_file}"
									 INPUT_FILE "${WORK_DIR}/library.in"
									 OUTPUT_VARIABLE out
									 RESULT_VARIABLE result )
	string( JSON count LENGTH "${out}" diagnostics )
	if( NOT result EQUAL 1 OR NOT count EQUAL 1 )
		message( FATAL_ERROR "--check of ${name} gave ${result}:\n${out}" )
	endif()
	string( JSON found GET "${out}" diagnostics 0 file )
	if( NOT found STREQUAL library_file )
		message( FATAL_ERROR "--check of ${name} named '${found}':\n${out}" )
	endif()
endforeach()

# --complete lists what can be typed at a position, in a program that is not
# finished: here, members before the if has its endif
file( WRITE "${WORK_DIR}/complete.bas" "class Point\n\tvar across = 0\nendclass\n\nfunction Main( )\n\tvar point = Point( )\n\tif point.\nendfunction\n" )
execute_process( COMMAND "${COMPILER}" --complete=7:11 complete.bas
								 WORKING_DIRECTORY "${WORK_DIR}"
								 OUTPUT_VARIABLE compile_output
								 RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "--complete gave ${result}:\n${compile_output}" )
endif()
string( JSON label GET "${compile_output}" completions 0 label )
string( JSON detail GET "${compile_output}" completions 0 detail )
if( NOT label STREQUAL "across" OR NOT detail STREQUAL "Int64" )
	message( FATAL_ERROR "--complete gave:\n${compile_output}" )
endif()

# Built in types have members too, such as a vector
file( WRITE "${WORK_DIR}/vector.bas" "function F( v as std.simd.Float64x8 )\n\tv.\nendfunction\n\nfunction Main( )\nendfunction\n" )
execute_process( COMMAND "${COMPILER}" --complete=2:4 vector.bas
								 WORKING_DIRECTORY "${WORK_DIR}"
								 OUTPUT_VARIABLE out )
string( JSON label GET "${out}" completions 0 label )
if( NOT label STREQUAL "algebraic_add" )
	message( FATAL_ERROR "--complete of a vector gave:\n${out}" )
endif()

# The libraries that come with the compiler can be completed in an import
file( WRITE "${WORK_DIR}/import.bas" "import std.js\n\nfunction Main( )\nendfunction\n" )
execute_process( COMMAND "${COMPILER}" --complete=1:14 import.bas
								 WORKING_DIRECTORY "${WORK_DIR}"
								 OUTPUT_VARIABLE out )
string( FIND "${out}" [["label":"json","kind":"module"]] found )
if( found EQUAL -1 )
	message( FATAL_ERROR "--complete of an import gave:\n${out}" )
endif()
