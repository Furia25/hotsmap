/*
 * hotsmap/detail/bits.hpp - small bit/integer helpers (internal).
 */

#ifndef HOTSMAP_DETAIL_BITS_HPP
# define HOTSMAP_DETAIL_BITS_HPP

# include "../config.hpp"

# include <cstddef>
# include <stdexcept>
# include <stdint.h>

namespace hotsmap
{
namespace detail
{

/* C++98 std::conditional. */
template <bool Cond, class A, class B>
struct conditional { typedef A type; };

template <class A, class B>
struct conditional<false, A, B> { typedef B type; };

/* C++98 std::enable_if. */
template <bool Cond, class T = void>
struct enable_if {};

template <class T>
struct enable_if<true, T> { typedef T type; };

/* Build a 64-bit constant without relying on the (C++11) 'ULL' suffix. */
inline uint64_t make_u64(uint32_t hi, uint32_t lo)
{
	return (static_cast<uint64_t>(hi) << 32) | lo;
}

/* Reduce a 64-bit value to size_t (xor-fold on 32-bit platforms). */
inline std::size_t fold64(uint64_t k)
{
	if (sizeof(std::size_t) >= 8)
		return static_cast<std::size_t>(k);
	return static_cast<std::size_t>(k ^ (k >> 32));
}

/* Final avalanche step (MurmurHash3 fmix64). Every input bit affects every
 * output bit, so both the low bits (slot index) and the high bits (7-bit tag)
 * of the result are usable even if the user's hash function is weak. */
inline std::size_t mix(std::size_t x)
{
	uint64_t k = static_cast<uint64_t>(x);
	k ^= k >> 33;
	k *= make_u64(0xff51afd7u, 0xed558ccdu);
	k ^= k >> 33;
	k *= make_u64(0xc4ceb9feu, 0x1a85ec53u);
	k ^= k >> 33;
	return static_cast<std::size_t>(k);
}

/* Smallest power of two >= n (1 for n == 0). Throws on overflow. */
inline std::size_t ceil_pow2(std::size_t n)
{
	std::size_t p = 1;
	while (p < n)
	{
		if (p > (static_cast<std::size_t>(-1) >> 1))
			throw std::length_error("hotsmap: capacity overflow");
		p <<= 1;
	}
	return p;
}

} /* namespace detail */
} /* namespace hotsmap */

#endif /* HOTSMAP_DETAIL_BITS_HPP */
