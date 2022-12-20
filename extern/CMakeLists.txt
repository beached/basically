# Copyright (c) Darrell Wright
#
# Distributed under the Boost Software License, Version 1.0. (See accompanying
# file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
#
# Official repository: https://github.com/beached/daw_json_link
#

include(FetchContent)

set(DAW_ENABLE_TESTING OFF)

FetchContent_Declare(
        libtemp_file
        GIT_REPOSITORY https://github.com/beached/libtemp_file.git
        GIT_TAG master
)

FetchContent_Declare(
        daw_sqlite_helper
        GIT_REPOSITORY https://github.com/beached/sqlite_helper
)

FetchContent_Declare(
        daw_header_libraries
        GIT_REPOSITORY https://github.com/beached/header_libraries
)

FetchContent_MakeAvailable( libtemp_file daw_sqlite_helper daw_header_libraries )

