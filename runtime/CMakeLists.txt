# The runtime library: what compiled programs need that is easier to get from
# C++ than to write in Basically.  The prelude calls it with LIB "basically_runtime".
# Compiled programs use it, the compiler does not.  It is a shared library so
# that lli can load it when running the tests
add_library( basically_runtime SHARED basically_runtime.cpp basically_tasks.cpp )
find_package( Threads REQUIRED )
target_link_libraries( basically_runtime PRIVATE Threads::Threads )
target_compile_features( basically_runtime PRIVATE cxx_std_20 )
set_target_properties( basically_runtime PROPERTIES CXX_VISIBILITY_PRESET hidden )
# The project's options, such as sanitizers, would make it need their runtimes
# in every program that loads it
set_property( TARGET basically_runtime PROPERTY COMPILE_OPTIONS -Wall -Wextra -Werror )
set_property( TARGET basically_runtime PROPERTY LINK_OPTIONS "" )
