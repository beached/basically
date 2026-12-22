# A C library with functions that pass and give structs by value, which the
# FFI tests call as LIB "basically_test_abi".  It is added before LLVM's
# options, which are for C++
add_library( basically_test_abi SHARED abi_test.c )
# It is C, so the project's C++ warning options do not apply
set_property( TARGET basically_test_abi PROPERTY COMPILE_OPTIONS "" )
