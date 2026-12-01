/*
 * Shared includes for the test-suite. The same sources are built against the
 * multi-header tree (include/) and against the amalgamated single header
 * (single_include/) by defining HOTSMAP_TEST_SINGLE_HEADER.
 */

#ifndef HOTSMAP_TESTS_COMMON_HPP
# define HOTSMAP_TESTS_COMMON_HPP

# ifdef HOTSMAP_TEST_SINGLE_HEADER
#  include "hotsmap.hpp"
# else
#  include <hotsmap/hotsmap.hpp>
# endif

# include "test.hpp"

#endif
