/*
 * hotsmap/config.hpp - version, language-standard detection, tunables.
 */

#ifndef HOTSMAP_CONFIG_HPP
# define HOTSMAP_CONFIG_HPP

# define HOTSMAP_VERSION_MAJOR 1
# define HOTSMAP_VERSION_MINOR 0
# define HOTSMAP_VERSION_PATCH 0
# define HOTSMAP_VERSION_STRING "1.0.0"

/* HOTSMAP_CXX11 is 1 when the compiler is in C++11 mode or later.
 * The library is written for C++98; the C++11 extras (move semantics,
 * initializer_list, noexcept) are strictly optional. */
# if (defined(__cplusplus) && __cplusplus >= 201103L) \
	|| (defined(_MSVC_LANG) && _MSVC_LANG >= 201103L)
#  define HOTSMAP_CXX11 1
#  define HOTSMAP_NOEXCEPT noexcept
# else
#  define HOTSMAP_CXX11 0
#  define HOTSMAP_NOEXCEPT
# endif

/* Defaults used by HashMap. Override them before including the library. */
# ifndef HOTSMAP_DEFAULT_MAX_LOAD_FACTOR
#  define HOTSMAP_DEFAULT_MAX_LOAD_FACTOR 0.65f
# endif
# ifndef HOTSMAP_DEFAULT_GROWTH_FACTOR
#  define HOTSMAP_DEFAULT_GROWTH_FACTOR 2.0f
# endif

/* C++98 static assertion. Use inside a class or namespace scope. */
# define HOTSMAP_STATIC_ASSERT(cond, name) \
	typedef char hotsmap_static_assert_##name[(cond) ? 1 : -1]

#endif /* HOTSMAP_CONFIG_HPP */
