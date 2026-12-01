/*
 * hotsmap/hashmap.hpp - open-addressing hash map for C++98.
 *
 * Design
 *   - One byte of metadata per slot: EMPTY (0xFF), DELETED (0xFE, tombstone)
 *     or a 7-bit tag taken from the *high* bits of the hash. The tag filters
 *     out most key comparisons while probing.
 *   - Power-of-two capacity, linear probing. Every hash goes through an
 *     avalanche step first, so weak user hashers do not cluster.
 *   - Erasing a slot whose successor is EMPTY leaves no tombstone.
 *   - The table never fills up: used + tombstones < capacity at all times,
 *     so a probe always ends on an EMPTY slot.
 *
 * Interface: mirrors std::unordered_map where it makes sense (see README).
 *
 * Exception safety: insert / operator[] / reserve / rehash / copy give the
 * strong guarantee (a throwing hasher, key or value copy leaves the map
 * unchanged). Destructors of Key and Value must not throw.
 *
 * Invalidation: any insertion of a new key may rehash and invalidates all
 * iterators, pointers and references. erase() only invalidates the erased
 * element. reserve() / rehash() / shrink_to_fit() invalidate everything.
 */

#ifndef HOTSMAP_HASHMAP_HPP
# define HOTSMAP_HASHMAP_HPP

# include "config.hpp"
# include "hash.hpp"
# include "detail/bits.hpp"
# include "detail/raw_storage.hpp"

# include <algorithm>
# include <cstddef>
# include <cstring>
# include <functional>
# include <iterator>
# include <new>
# include <stdexcept>
# include <utility>
# if HOTSMAP_CXX11
#  include <initializer_list>
# endif

namespace hotsmap
{

namespace detail
{
struct Meta
{
	enum { EMPTY = 0xFF, DELETED = 0xFE };

	static bool is_occupied(unsigned char m) { return m < 0x80; }

	/* Top 7 bits of the hash (the low bits are used for the slot index). */
	static unsigned char tag(std::size_t hash)
	{
		return static_cast<unsigned char>(hash >> (sizeof(std::size_t) * 8 - 7));
	}

private:
	Meta();
};
} /* namespace detail */

template < class Key, class Value,
			class HashFunctor = Hash<Key>,
			class KeyEqual = std::equal_to<Key> >
class HashMap
{
public:
	typedef Key							key_type;
	typedef Value						mapped_type;
	typedef std::pair<const Key, Value>	value_type;
	typedef std::size_t					size_type;
	typedef std::ptrdiff_t				difference_type;
	typedef HashFunctor					hasher;
	typedef KeyEqual					key_equal;
	typedef value_type&					reference;
	typedef const value_type&			const_reference;
	typedef value_type*					pointer;
	typedef const value_type*			const_pointer;

private:
	typedef detail::Meta					Meta;
	typedef detail::RawStorage<value_type>	Slot;

	enum { DEFAULT_CAPACITY = 16, MIN_CAPACITY = 8 };
	static const size_type npos = static_cast<size_type>(-1);

public:
	/* ------------------------------------------------------------------ */
	/* Iterators (forward). iterator converts to const_iterator.           */
	/* ------------------------------------------------------------------ */

	template <bool IsConst>
	class basic_iterator
	{
		typedef typename detail::conditional<IsConst, const HashMap, HashMap>::type map_type;

	public:
		typedef std::forward_iterator_tag	iterator_category;
		typedef std::pair<const Key, Value>	value_type;
		typedef std::ptrdiff_t				difference_type;
		typedef typename detail::conditional<IsConst, const value_type*, value_type*>::type	pointer;
		typedef typename detail::conditional<IsConst, const value_type&, value_type&>::type	reference;

		basic_iterator() : map_(0), index_(0) {}

		basic_iterator(const basic_iterator& other)
			: map_(other.map_), index_(other.index_) {}

		basic_iterator&	operator=(const basic_iterator& other)
		{
			map_ = other.map_;
			index_ = other.index_;
			return *this;
		}

		/* iterator -> const_iterator (and nothing else). */
		template <bool O>
		basic_iterator(const basic_iterator<O>& other,
			typename detail::enable_if<IsConst && !O, int>::type = 0)
			: map_(other.map_), index_(other.index_) {}

		reference	operator*() const	{ return *map_->slots_[index_].ptr(); }
		pointer		operator->() const	{ return map_->slots_[index_].ptr(); }

		basic_iterator&	operator++()
		{
			++index_;
			skip();
			return *this;
		}

		basic_iterator	operator++(int)
		{
			basic_iterator tmp(*this);
			++(*this);
			return tmp;
		}

		template <bool O>
		bool operator==(const basic_iterator<O>& o) const
		{ return map_ == o.map_ && index_ == o.index_; }

		template <bool O>
		bool operator!=(const basic_iterator<O>& o) const
		{ return !(*this == o); }

	private:
		friend class HashMap;
		template <bool O> friend class basic_iterator;

		basic_iterator(map_type* map, size_type index) : map_(map), index_(index) {}

		void skip()
		{
			while (index_ < map_->cap_ && !Meta::is_occupied(map_->meta_[index_]))
				++index_;
		}

		map_type*	map_;
		size_type	index_;
	};

	typedef basic_iterator<false>	iterator;
	typedef basic_iterator<true>	const_iterator;

	/* ------------------------------------------------------------------ */
	/* Construction / destruction                                          */
	/* ------------------------------------------------------------------ */

	HashMap()
		: slots_(0), meta_(0), cap_(0), used_(0), tomb_(0), max_fill_(0),
		max_load_(HOTSMAP_DEFAULT_MAX_LOAD_FACTOR),
		growth_(HOTSMAP_DEFAULT_GROWTH_FACTOR), hash_(), eq_()
	{}

	/* 'capacity' is the initial number of slots (rounded up to a power of
	 * two); use reserve() to think in number of elements instead. */
	explicit HashMap(size_type capacity,
		float max_load_factor = HOTSMAP_DEFAULT_MAX_LOAD_FACTOR,
		float growth_factor = HOTSMAP_DEFAULT_GROWTH_FACTOR)
		: slots_(0), meta_(0), cap_(0), used_(0), tomb_(0), max_fill_(0),
		max_load_(check_load(max_load_factor)),
		growth_(check_growth(growth_factor)), hash_(), eq_()
	{
		if (capacity != 0)
			this->init_empty(detail::ceil_pow2(capacity < size_type(MIN_CAPACITY) ? size_type(MIN_CAPACITY) : capacity));
	}

	HashMap(size_type capacity, const hasher& h, const key_equal& e = key_equal())
		: slots_(0), meta_(0), cap_(0), used_(0), tomb_(0), max_fill_(0),
		max_load_(HOTSMAP_DEFAULT_MAX_LOAD_FACTOR),
		growth_(HOTSMAP_DEFAULT_GROWTH_FACTOR), hash_(h), eq_(e)
	{
		if (capacity != 0)
			this->init_empty(detail::ceil_pow2(capacity < size_type(MIN_CAPACITY) ? size_type(MIN_CAPACITY) : capacity));
	}

	template <class InputIt>
	HashMap(InputIt first, InputIt last)
		: slots_(0), meta_(0), cap_(0), used_(0), tomb_(0), max_fill_(0),
		max_load_(HOTSMAP_DEFAULT_MAX_LOAD_FACTOR),
		growth_(HOTSMAP_DEFAULT_GROWTH_FACTOR), hash_(), eq_()
	{
		try { this->insert(first, last); }
		catch (...) { this->release_storage(); throw; }
	}

	HashMap(const HashMap& other)
		: slots_(0), meta_(0), cap_(0), used_(0), tomb_(0), max_fill_(0),
		max_load_(other.max_load_), growth_(other.growth_),
		hash_(other.hash_), eq_(other.eq_)
	{
		if (other.cap_ != 0)
			this->copy_storage_from(other);
	}

	HashMap&	operator=(const HashMap& other)
	{
		if (this != &other)
		{
			HashMap tmp(other);
			this->swap(tmp);
		}
		return *this;
	}

# if HOTSMAP_CXX11
	HashMap(HashMap&& other) noexcept
		: slots_(other.slots_), meta_(other.meta_), cap_(other.cap_),
		used_(other.used_), tomb_(other.tomb_), max_fill_(other.max_fill_),
		max_load_(other.max_load_), growth_(other.growth_),
		hash_(std::move(other.hash_)), eq_(std::move(other.eq_))
	{
		other.slots_ = 0;
		other.meta_ = 0;
		other.cap_ = other.used_ = other.tomb_ = other.max_fill_ = 0;
	}

	HashMap&	operator=(HashMap&& other) noexcept
	{
		if (this != &other)
		{
			HashMap tmp(std::move(other));
			this->swap(tmp);
		}
		return *this;
	}

	HashMap(std::initializer_list<value_type> init)
		: slots_(0), meta_(0), cap_(0), used_(0), tomb_(0), max_fill_(0),
		max_load_(HOTSMAP_DEFAULT_MAX_LOAD_FACTOR),
		growth_(HOTSMAP_DEFAULT_GROWTH_FACTOR), hash_(), eq_()
	{
		try { this->insert(init.begin(), init.end()); }
		catch (...) { this->release_storage(); throw; }
	}
# endif

	~HashMap()
	{
		this->release_storage();
	}

	/* ------------------------------------------------------------------ */
	/* Iteration                                                           */
	/* ------------------------------------------------------------------ */

	iterator		begin()			{ iterator it(this, 0); it.skip(); return it; }
	const_iterator	begin() const	{ const_iterator it(this, 0); it.skip(); return it; }
	const_iterator	cbegin() const	{ return this->begin(); }
	iterator		end()			{ return iterator(this, cap_); }
	const_iterator	end() const		{ return const_iterator(this, cap_); }
	const_iterator	cend() const	{ return this->end(); }

	/* ------------------------------------------------------------------ */
	/* Capacity                                                            */
	/* ------------------------------------------------------------------ */

	bool		empty() const		{ return used_ == 0; }
	size_type	size() const		{ return used_; }
	size_type	max_size() const	{ return (static_cast<size_type>(-1) >> 1) / sizeof(Slot); }

	/* Number of slots currently allocated (always 0 or a power of two). */
	size_type	capacity() const	{ return cap_; }

	/* ------------------------------------------------------------------ */
	/* Lookup                                                              */
	/* ------------------------------------------------------------------ */

	iterator find(const key_type& key)
	{
		const size_type i = this->find_index(key);
		return i == npos ? this->end() : iterator(this, i);
	}

	const_iterator find(const key_type& key) const
	{
		const size_type i = this->find_index(key);
		return i == npos ? this->end() : const_iterator(this, i);
	}

	size_type	count(const key_type& key) const	{ return this->find_index(key) != npos ? 1 : 0; }
	bool		contains(const key_type& key) const	{ return this->find_index(key) != npos; }
	bool		contain(const key_type& key) const	{ return this->contains(key); } /* legacy name */

	/* Throws std::out_of_range if the key is absent. */
	mapped_type& at(const key_type& key)
	{
		const size_type i = this->find_index(key);
		if (i == npos)
			throw std::out_of_range("hotsmap::HashMap::at: key not found");
		return slots_[i].ptr()->second;
	}

	const mapped_type& at(const key_type& key) const
	{
		const size_type i = this->find_index(key);
		if (i == npos)
			throw std::out_of_range("hotsmap::HashMap::at: key not found");
		return slots_[i].ptr()->second;
	}

	/* Value for 'key', or a copy of 'fallback' when absent. */
	mapped_type get_or(const key_type& key, const mapped_type& fallback) const
	{
		const size_type i = this->find_index(key);
		return i == npos ? fallback : slots_[i].ptr()->second;
	}

	std::pair<iterator, iterator> equal_range(const key_type& key)
	{
		iterator first = this->find(key);
		iterator last = first;
		if (last != this->end())
			++last;
		return std::make_pair(first, last);
	}

	std::pair<const_iterator, const_iterator> equal_range(const key_type& key) const
	{
		const_iterator first = this->find(key);
		const_iterator last = first;
		if (last != this->end())
			++last;
		return std::make_pair(first, last);
	}

	/* Finds the key or inserts it with a value-initialised mapped_type. */
	mapped_type& operator[](const key_type& key)
	{
		const size_type	h = this->hash_key(key);
		size_type		free_slot = npos;
		size_type		i = cap_ != 0 ? this->locate(key, h, free_slot) : npos;

		if (i == npos)
			i = this->insert_missing(key, mapped_type(), h, free_slot);
		return slots_[i].ptr()->second;
	}

	/* ------------------------------------------------------------------ */
	/* Modifiers                                                           */
	/* ------------------------------------------------------------------ */

	/* Inserts if the key is absent. Never overwrites (like std::unordered_map).
	 * Returns the element and whether an insertion took place. */
	std::pair<iterator, bool> insert(const value_type& val)
	{
		const size_type	h = this->hash_key(val.first);
		size_type		free_slot = npos;
		size_type		i = cap_ != 0 ? this->locate(val.first, h, free_slot) : npos;

		if (i != npos)
			return std::make_pair(iterator(this, i), false);
		i = this->insert_missing(val.first, val.second, h, free_slot);
		return std::make_pair(iterator(this, i), true);
	}

	template <class InputIt>
	void insert(InputIt first, InputIt last)
	{
		for (; first != last; ++first)
			this->insert(*first);
	}

	/* Inserts, or overwrites the mapped value if the key already exists.
	 * The bool is true when a new element was created. */
	std::pair<iterator, bool> insert_or_assign(const key_type& key, const mapped_type& value)
	{
		const size_type	h = this->hash_key(key);
		size_type		free_slot = npos;
		size_type		i = cap_ != 0 ? this->locate(key, h, free_slot) : npos;

		if (i != npos)
		{
			slots_[i].ptr()->second = value;
			return std::make_pair(iterator(this, i), false);
		}
		i = this->insert_missing(key, value, h, free_slot);
		return std::make_pair(iterator(this, i), true);
	}

	/* Returns the number of erased elements (0 or 1). */
	size_type erase(const key_type& key)
	{
		const size_type i = this->find_index(key);
		if (i == npos)
			return 0;
		this->erase_at(i);
		return 1;
	}

	/* Returns the iterator following the erased element. */
	iterator erase(const_iterator pos)
	{
		this->erase_at(pos.index_);
		iterator next(this, pos.index_);
		next.skip();
		return next;
	}

	iterator erase(iterator pos)
	{
		return this->erase(const_iterator(pos));
	}

	iterator erase(const_iterator first, const_iterator last)
	{
		for (size_type i = first.index_; i != last.index_; ++i)
		{
			if (Meta::is_occupied(meta_[i]))
				this->erase_at(i);
		}
		return iterator(this, last.index_);
	}

	/* Removes every element, keeps the allocated slots. */
	void clear()
	{
		this->destroy_elements();
		if (meta_ != 0)
			std::memset(meta_, Meta::EMPTY, cap_);
		used_ = 0;
		tomb_ = 0;
	}

	void swap(HashMap& other) HOTSMAP_NOEXCEPT
	{
		using std::swap;
		swap(slots_, other.slots_);
		swap(meta_, other.meta_);
		swap(cap_, other.cap_);
		swap(used_, other.used_);
		swap(tomb_, other.tomb_);
		swap(max_fill_, other.max_fill_);
		swap(max_load_, other.max_load_);
		swap(growth_, other.growth_);
		swap(hash_, other.hash_);
		swap(eq_, other.eq_);
	}

	/* ------------------------------------------------------------------ */
	/* Hash policy                                                         */
	/* ------------------------------------------------------------------ */

	/* used slots / allocated slots (tombstones not counted). */
	float load_factor() const
	{
		return cap_ == 0 ? 0.0f : static_cast<float>(used_) / static_cast<float>(cap_);
	}

	float max_load_factor() const	{ return max_load_; }
	float growth_factor() const		{ return growth_; }

	/* Takes effect on the next insertion. Must be in (0, 1). */
	void max_load_factor(float ml)
	{
		max_load_ = check_load(ml);
		max_fill_ = fill_limit(cap_, max_load_);
	}

	/* Makes room for 'count' elements: inserting up to that many will not
	 * rehash. */
	void reserve(size_type count)
	{
		if (count == 0)
			return;
		const size_type want = count > used_ ? count : used_;
		const size_type wanted = this->capacity_for(want);
		if (wanted > cap_)
			this->rebuild(wanted);
		else if (tomb_ != 0 && want + tomb_ > max_fill_)
			this->rebuild(cap_);	/* purge tombstones */
	}

	/* Sets the slot count to at least 'slots', and enough for size() elements.
	 * rehash(0) shrinks the table as much as possible. */
	void rehash(size_type slots)
	{
		if (used_ == 0 && slots == 0)
		{
			this->release_storage();
			return;
		}
		size_type target = this->capacity_for(used_);
		if (slots > target)
			target = detail::ceil_pow2(slots);
		if (target != cap_ || tomb_ != 0)
			this->rebuild(target);
	}

	/* Releases unused slots and tombstones. */
	void shrink_to_fit()
	{
		this->rehash(0);
	}

	hasher		hash_function() const	{ return hash_; }
	key_equal	key_eq() const			{ return eq_; }

	/* ------------------------------------------------------------------ */
	/* Debugging                                                           */
	/* ------------------------------------------------------------------ */

	/* O(capacity) self-check of every internal invariant (counters, tags,
	 * probe-chain reachability of each key). For tests and debugging. */
	bool check_invariants() const
	{
		if ((cap_ == 0) != (meta_ == 0) || (cap_ == 0) != (slots_ == 0))
			return false;
		if (cap_ == 0)
			return used_ == 0 && tomb_ == 0 && max_fill_ == 0;
		if ((cap_ & (cap_ - 1)) != 0 || max_fill_ >= cap_ || used_ + tomb_ >= cap_)
			return false;

		size_type occupied = 0;
		size_type deleted = 0;
		for (size_type i = 0; i < cap_; ++i)
		{
			const unsigned char m = meta_[i];
			if (Meta::is_occupied(m))
			{
				++occupied;
				const key_type&	key = slots_[i].ptr()->first;
				const size_type	h = this->hash_key(key);
				if (m != Meta::tag(h) || this->find_index(key) != i)
					return false;
			}
			else if (m == Meta::DELETED)
				++deleted;
			else if (m != Meta::EMPTY)
				return false;
		}
		return occupied == used_ && deleted == tomb_;
	}

private:
	Slot*			slots_;
	unsigned char*	meta_;
	size_type		cap_;		/* slots allocated: 0 or a power of two */
	size_type		used_;		/* live elements */
	size_type		tomb_;		/* DELETED slots */
	size_type		max_fill_;	/* used_ + tomb_ stays <= this before an insertion */
	float			max_load_;
	float			growth_;
	hasher			hash_;
	key_equal		eq_;

	/* ---- parameter checks ---- */

	static float check_load(float ml)
	{
		if (!(ml > 0.0f && ml < 1.0f))
			throw std::invalid_argument("hotsmap::HashMap: max_load_factor must be in (0, 1)");
		return ml;
	}

	static float check_growth(float g)
	{
		if (!(g > 1.0f))
			throw std::invalid_argument("hotsmap::HashMap: growth_factor must be > 1");
		return g;
	}

	/* ---- sizing ---- */

	/* Elements a table of 'cap' slots accepts before it must rehash. Always
	 * < cap, which guarantees at least one EMPTY slot. */
	static size_type fill_limit(size_type cap, float load)
	{
		if (cap == 0)
			return 0;
		const size_type limit =
			static_cast<size_type>(static_cast<double>(cap) * static_cast<double>(load));
		return limit >= cap ? cap - 1 : limit;
	}

	static size_type double_capacity(size_type cap)
	{
		if (cap > (static_cast<size_type>(-1) >> 1))
			throw std::length_error("hotsmap::HashMap: capacity overflow");
		return cap << 1;
	}

	/* Smallest valid capacity able to hold 'count' elements. */
	size_type capacity_for(size_type count) const
	{
		size_type cap = MIN_CAPACITY;
		while (fill_limit(cap, max_load_) < count)
			cap = double_capacity(cap);
		return cap;
	}

	size_type grown_capacity(size_type cap) const
	{
		const double want = static_cast<double>(cap) * static_cast<double>(growth_);
		if (want >= static_cast<double>((static_cast<size_type>(-1) >> 1) + 1))
			throw std::length_error("hotsmap::HashMap: capacity overflow");
		size_type n = static_cast<size_type>(want);
		if (static_cast<double>(n) < want)
			++n;									/* ceil */
		n = detail::ceil_pow2(n);
		return n > cap ? n : double_capacity(cap);	/* always strictly larger */
	}

	/* ---- hashing and probing ---- */

	size_type hash_key(const key_type& key) const
	{
		return detail::mix(hash_(key));
	}

	size_type find_index(const key_type& key) const
	{
		if (cap_ == 0)
			return npos;
		const size_type			h = this->hash_key(key);
		const size_type			mask = cap_ - 1;
		const unsigned char		tag = Meta::tag(h);
		size_type				i = h & mask;

		for (size_type n = 0; n < cap_; ++n)
		{
			const unsigned char m = meta_[i];
			if (m == Meta::EMPTY)
				return npos;
			if (m == tag && eq_(slots_[i].ptr()->first, key))
				return i;
			i = (i + 1) & mask;
		}
		return npos;
	}

	/* Like find_index, but also reports the first reusable slot (tombstone or
	 * EMPTY) met on the way. Requires cap_ != 0. */
	size_type locate(const key_type& key, size_type h, size_type& first_free) const
	{
		const size_type			mask = cap_ - 1;
		const unsigned char		tag = Meta::tag(h);
		size_type				i = h & mask;

		first_free = npos;
		for (size_type n = 0; n < cap_; ++n)
		{
			const unsigned char m = meta_[i];
			if (m == Meta::EMPTY)
			{
				if (first_free == npos)
					first_free = i;
				return npos;
			}
			if (m == Meta::DELETED)
			{
				if (first_free == npos)
					first_free = i;
			}
			else if (m == tag && eq_(slots_[i].ptr()->first, key))
				return i;
			i = (i + 1) & mask;
		}
		return npos;
	}

	/* ---- insertion internals ---- */

	/* Inserts a key known to be absent. 'free_slot' comes from locate(). */
	size_type insert_missing(const key_type& key, const mapped_type& val,
		size_type h, size_type free_slot)
	{
		if (used_ + tomb_ >= max_fill_)
		{
			/* key/val may live inside the storage rebuild() is about to free. */
			const value_type keep(key, val);
			this->make_room();
			return this->place_new(keep, h);
		}
		slots_[free_slot].construct(key, val);	/* may throw: nothing modified yet */
		return this->commit(free_slot, h);
	}

	/* Table without tombstones: first non-occupied slot of the probe chain. */
	size_type place_new(const value_type& val, size_type h)
	{
		const size_type	mask = cap_ - 1;
		size_type		i = h & mask;

		while (Meta::is_occupied(meta_[i]))
			i = (i + 1) & mask;
		slots_[i].construct(val);
		return this->commit(i, h);
	}

	size_type commit(size_type i, size_type h)
	{
		if (meta_[i] == Meta::DELETED)
			--tomb_;
		meta_[i] = Meta::tag(h);
		++used_;
		return i;
	}

	/* Called when used_ + tomb_ reached max_fill_: grow, or just purge the
	 * tombstones when the table is mostly dead slots. */
	void make_room()
	{
		size_type target = cap_;

		if (cap_ == 0)
			target = DEFAULT_CAPACITY;
		else if (used_ >= max_fill_ - max_fill_ / 4)
			target = this->grown_capacity(cap_);
		while (fill_limit(target, max_load_) <= used_)
			target = double_capacity(target);
		this->rebuild(target);
	}

	/* ---- erase internals ---- */

	void erase_at(size_type i)
	{
		slots_[i].destroy();
		--used_;
		/* If the probe chain ends right after i, the slot can go back to EMPTY:
		 * no tombstone needed. */
		if (meta_[(i + 1) & (cap_ - 1)] == Meta::EMPTY)
			meta_[i] = static_cast<unsigned char>(Meta::EMPTY);
		else
		{
			meta_[i] = static_cast<unsigned char>(Meta::DELETED);
			++tomb_;
		}
	}

	/* ---- storage management ---- */

	static void allocate(size_type cap, Slot*& slots, unsigned char*& meta)
	{
		meta = new unsigned char[cap];
		try { slots = new Slot[cap]; }
		catch (...) { delete[] meta; meta = 0; throw; }
		std::memset(meta, Meta::EMPTY, cap);
	}

	void init_empty(size_type cap)
	{
		allocate(cap, slots_, meta_);
		cap_ = cap;
		max_fill_ = fill_limit(cap, max_load_);
	}

	void destroy_elements()
	{
		for (size_type i = 0; i < cap_; ++i)
		{
			if (Meta::is_occupied(meta_[i]))
				slots_[i].destroy();
		}
	}

	void release_storage()
	{
		this->destroy_elements();
		delete[] slots_;
		delete[] meta_;
		slots_ = 0;
		meta_ = 0;
		cap_ = 0;
		used_ = 0;
		tomb_ = 0;
		max_fill_ = 0;
	}

	/* Position-preserving copy (tombstones included, so no rehashing).
	 * Requires an empty, unallocated *this. Strong guarantee. */
	void copy_storage_from(const HashMap& other)
	{
		Slot*			ns;
		unsigned char*	nm;

		allocate(other.cap_, ns, nm);
		try
		{
			for (size_type i = 0; i < other.cap_; ++i)
			{
				const unsigned char m = other.meta_[i];
				if (Meta::is_occupied(m))
				{
					ns[i].construct(*other.slots_[i].ptr());
					nm[i] = m;	/* only after a successful construct */
				}
				else
					nm[i] = m;
			}
		}
		catch (...)
		{
			for (size_type i = 0; i < other.cap_; ++i)
			{
				if (Meta::is_occupied(nm[i]))
					ns[i].destroy();
			}
			delete[] ns;
			delete[] nm;
			throw;
		}
		slots_ = ns;
		meta_ = nm;
		cap_ = other.cap_;
		used_ = other.used_;
		tomb_ = other.tomb_;
		max_fill_ = other.max_fill_;
	}

	/* Moves every element into a fresh table of 'new_cap' slots (power of
	 * two, fill_limit(new_cap) >= used_). Elements are copied, then the old
	 * table is destroyed: on any exception the map is left untouched. */
	void rebuild(size_type new_cap)
	{
		Slot*			ns;
		unsigned char*	nm;
		const size_type	mask = new_cap - 1;

		allocate(new_cap, ns, nm);
		try
		{
			for (size_type i = 0; i < cap_; ++i)
			{
				if (!Meta::is_occupied(meta_[i]))
					continue;
				const value_type&	val = *slots_[i].ptr();
				const size_type		h = this->hash_key(val.first);
				size_type			j = h & mask;

				while (Meta::is_occupied(nm[j]))
					j = (j + 1) & mask;
				ns[j].construct(val);
				nm[j] = Meta::tag(h);
			}
		}
		catch (...)
		{
			for (size_type j = 0; j < new_cap; ++j)
			{
				if (Meta::is_occupied(nm[j]))
					ns[j].destroy();
			}
			delete[] ns;
			delete[] nm;
			throw;
		}
		this->destroy_elements();
		delete[] slots_;
		delete[] meta_;
		slots_ = ns;
		meta_ = nm;
		cap_ = new_cap;
		tomb_ = 0;
		max_fill_ = fill_limit(new_cap, max_load_);
	}
};

/* ---------------------------------------------------------------------- */
/* Non-member functions                                                    */
/* ---------------------------------------------------------------------- */

/* Same size and, for every key, an equal mapped value. Needs operator== on
 * the mapped type. */
template <class K, class V, class H, class E>
bool operator==(const HashMap<K, V, H, E>& lhs, const HashMap<K, V, H, E>& rhs)
{
	if (lhs.size() != rhs.size())
		return false;
	for (typename HashMap<K, V, H, E>::const_iterator it = lhs.begin(); it != lhs.end(); ++it)
	{
		typename HashMap<K, V, H, E>::const_iterator other = rhs.find(it->first);
		if (other == rhs.end() || !(other->second == it->second))
			return false;
	}
	return true;
}

template <class K, class V, class H, class E>
bool operator!=(const HashMap<K, V, H, E>& lhs, const HashMap<K, V, H, E>& rhs)
{
	return !(lhs == rhs);
}

template <class K, class V, class H, class E>
void swap(HashMap<K, V, H, E>& lhs, HashMap<K, V, H, E>& rhs)
{
	lhs.swap(rhs);
}

} /* namespace hotsmap */

#endif /* HOTSMAP_HASHMAP_HPP */
