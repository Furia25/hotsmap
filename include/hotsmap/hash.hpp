/*
 * hotsmap/hash.hpp - default hash functors (C++98 has no std::hash).
 *
 *   hotsmap::Hash<Key>      default hasher used by HashMap
 *   hotsmap::hash_bytes     fast hash of a byte range
 *   hotsmap::hash_combine   mix a value into a running seed
 *   hotsmap::CStringHash / CStringEqual   content-based hashing of const char*
 *
 * Supported out of the box: integral types, bool, wchar_t, float, double,
 * long double, any T*, std::basic_string and std::pair of supported types.
 * For anything else (user structs, enums) specialise Hash<T> or pass your own
 * functor as the third HashMap template argument. For enums:
 *
 *     enum Color { RED, GREEN };
 *     HOTSMAP_HASH_ENUM(Color)
 *
 * The primary template is intentionally left undefined, so an unsupported key
 * type fails at compile time ("incomplete type Hash<Foo>").
 *
 * HashMap post-processes every hash with an avalanche step, so these functors
 * only have to be cheap and consistent with operator==, not perfectly mixed.
 */

#ifndef HOTSMAP_HASH_HPP
# define HOTSMAP_HASH_HPP

# include "config.hpp"
# include "detail/bits.hpp"

# include <cstddef>
# include <cstring>
# include <string>
# include <utility>
# include <stdint.h>

namespace hotsmap
{

template <typename Key>
struct Hash;

/* Hash of a byte range, 8 bytes per step (about 8x fewer dependent
 * multiplications than a byte-wise FNV). Not cryptographic and not stable
 * across platforms: do not persist its values. */
inline std::size_t hash_bytes(const void* data, std::size_t len)
{
	const unsigned char*	p = static_cast<const unsigned char*>(data);
	const uint64_t			k = detail::make_u64(0x9e3779b9u, 0x7f4a7c15u);	/* odd */
	uint64_t				h = static_cast<uint64_t>(len) * k;

	while (len >= 8)
	{
		uint64_t word;
		std::memcpy(&word, p, 8);
		h = (h ^ word) * k;
		h ^= h >> 32;
		p += 8;
		len -= 8;
	}
	if (len > 0)
	{
		/* Tail of 1..7 bytes, built byte by byte. A variable-size memcpy here
		 * costs a libc call and a store-forwarding stall: measured 2-3x slower
		 * lookups on ~20-byte string keys. */
		uint64_t word = 0;
		for (std::size_t i = 0; i < len; ++i)
			word |= static_cast<uint64_t>(p[i]) << (8 * i);
		h = (h ^ word) * k;
		h ^= h >> 32;
	}
	return detail::fold64(h);
}

/* Same recipe as boost::hash_combine. */
inline void hash_combine(std::size_t& seed, std::size_t value)
{
	seed ^= value
		+ static_cast<std::size_t>(detail::make_u64(0x9e3779b9u, 0x7f4a7c15u))
		+ (seed << 6) + (seed >> 2);
}

namespace detail
{
/* 'long long' is not ISO C++98: silence -pedantic for these two typedefs
 * only, then use the names everywhere else. */
# if defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wlong-long"
# endif
	typedef long long			llong;
	typedef unsigned long long	ullong;
# if defined(__GNUC__)
#  pragma GCC diagnostic pop
# endif
} /* namespace detail */

# define HOTSMAP_HASH_INTEGRAL(type) \
template <> struct Hash<type> \
{ \
	std::size_t operator()(type key) const \
	{ return detail::fold64(static_cast<uint64_t>(key)); } \
};

HOTSMAP_HASH_INTEGRAL(bool)
HOTSMAP_HASH_INTEGRAL(char)
HOTSMAP_HASH_INTEGRAL(signed char)
HOTSMAP_HASH_INTEGRAL(unsigned char)
HOTSMAP_HASH_INTEGRAL(wchar_t)
HOTSMAP_HASH_INTEGRAL(short)
HOTSMAP_HASH_INTEGRAL(unsigned short)
HOTSMAP_HASH_INTEGRAL(int)
HOTSMAP_HASH_INTEGRAL(unsigned int)
HOTSMAP_HASH_INTEGRAL(long)
HOTSMAP_HASH_INTEGRAL(unsigned long)
HOTSMAP_HASH_INTEGRAL(detail::llong)
HOTSMAP_HASH_INTEGRAL(detail::ullong)
# if HOTSMAP_CXX11
HOTSMAP_HASH_INTEGRAL(char16_t)
HOTSMAP_HASH_INTEGRAL(char32_t)
# endif

# undef HOTSMAP_HASH_INTEGRAL

/* +0.0 and -0.0 compare equal, so they must hash equal. */
template <>
struct Hash<float>
{
	std::size_t operator()(float key) const
	{
		if (key == 0.0f)
			return 0;
		return hash_bytes(&key, sizeof(key));
	}
};

template <>
struct Hash<double>
{
	std::size_t operator()(double key) const
	{
		if (key == 0.0)
			return 0;
		return hash_bytes(&key, sizeof(key));
	}
};

/* long double may contain padding bytes (x87: 10 of 16 are significant), so
 * its object representation cannot be hashed directly. Split it into two
 * doubles instead. */
template <>
struct Hash<long double>
{
	std::size_t operator()(long double key) const
	{
		if (key == 0.0L)
			return 0;
		const double	hi = static_cast<double>(key);
		double			lo = static_cast<double>(key - static_cast<long double>(hi));
		if (lo != lo)	/* inf - inf */
			lo = 0.0;
		std::size_t		seed = Hash<double>()(hi);
		hash_combine(seed, Hash<double>()(lo));
		return seed;
	}
};

/* Pointers hash by address (same as std::hash). To hash C strings by content
 * use CStringHash / CStringEqual below. */
template <typename T>
struct Hash<T*>
{
	std::size_t operator()(T* ptr) const
	{
		return detail::fold64(static_cast<uint64_t>(reinterpret_cast<uintptr_t>(ptr)));
	}
};

template <class C, class Traits, class Alloc>
struct Hash<std::basic_string<C, Traits, Alloc> >
{
	std::size_t operator()(const std::basic_string<C, Traits, Alloc>& key) const
	{
		return hash_bytes(key.data(), key.size() * sizeof(C));
	}
};

template <class A, class B>
struct Hash<std::pair<A, B> >
{
	std::size_t operator()(const std::pair<A, B>& key) const
	{
		std::size_t seed = Hash<A>()(key.first);
		hash_combine(seed, Hash<B>()(key.second));
		return seed;
	}
};

/* HashMap<const char*, V, CStringHash, CStringEqual>: keys compared by
 * content. The map stores the pointers, not the characters: the strings must
 * outlive the map entries. */
struct CStringHash
{
	std::size_t operator()(const char* s) const
	{
		std::size_t len = 0;
		while (s[len])
			++len;
		return hash_bytes(s, len);
	}
};

struct CStringEqual
{
	bool operator()(const char* a, const char* b) const
	{
		while (*a && *a == *b)
		{
			++a;
			++b;
		}
		return *a == *b;
	}
};

} /* namespace hotsmap */

/* Usable at global scope. */
# define HOTSMAP_HASH_ENUM(EnumType) \
namespace hotsmap \
{ \
	template <> struct Hash<EnumType> \
	{ \
		std::size_t operator()(EnumType key) const \
		{ return static_cast<std::size_t>(key); } \
	}; \
}

#endif /* HOTSMAP_HASH_HPP */
