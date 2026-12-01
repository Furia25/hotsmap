/*
 * hotsmap/detail/raw_storage.hpp - properly aligned, uninitialised storage
 * for one T (internal). C++98 replacement for std::aligned_storage.
 *
 * RawStorage never tracks whether the object is alive: the owner (HashMap,
 * through its metadata bytes) is responsible for calling destroy().
 */

#ifndef HOTSMAP_DETAIL_RAW_STORAGE_HPP
# define HOTSMAP_DETAIL_RAW_STORAGE_HPP

# include "../config.hpp"

# include <cstddef>
# include <new>

namespace hotsmap
{
namespace detail
{

template <class T>
struct alignment_of
{
	struct probe { unsigned char c; T t; };
	static const std::size_t value = sizeof(probe) - sizeof(T);
};

template <std::size_t N> struct type_with_alignment { typedef long double type; };
template <> struct type_with_alignment<1> { typedef char   type; };
template <> struct type_with_alignment<2> { typedef short  type; };
template <> struct type_with_alignment<4> { typedef int    type; };
template <> struct type_with_alignment<8> { typedef double type; };

template <std::size_t Size, std::size_t Align>
union aligned_storage
{
	unsigned char raw[Size];
	typename type_with_alignment<Align>::type force_alignment;
};

template <class T>
class RawStorage
{
public:
	T*			ptr()		{ return static_cast<T*>(static_cast<void*>(buf_.raw)); }
	const T*	ptr() const	{ return static_cast<const T*>(static_cast<const void*>(buf_.raw)); }

	void construct(const T& val)
	{
		::new (static_cast<void*>(buf_.raw)) T(val);
	}

	/* Two-argument form, used to build std::pair in place (one copy only). */
	template <class A, class B>
	void construct(const A& a, const B& b)
	{
		::new (static_cast<void*>(buf_.raw)) T(a, b);
	}

	void destroy()
	{
		this->ptr()->~T();
	}

private:
	typedef aligned_storage<sizeof(T), alignment_of<T>::value> buffer_type;

	/* Fails to compile if the fallback alignment type is too weak. */
	HOTSMAP_STATIC_ASSERT(alignment_of<buffer_type>::value >= alignment_of<T>::value,
		storage_is_sufficiently_aligned);

	buffer_type buf_;
};

} /* namespace detail */
} /* namespace hotsmap */

#endif /* HOTSMAP_DETAIL_RAW_STORAGE_HPP */
