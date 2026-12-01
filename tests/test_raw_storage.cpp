#include "common.hpp"

#include <stdint.h>

using hotsmap::detail::RawStorage;
using hotsmap::detail::alignment_of;

namespace
{
	struct Counted
	{
		static int alive;
		int v;
		explicit Counted(int x = 0) : v(x) { ++alive; }
		Counted(const Counted& o) : v(o.v) { ++alive; }
		~Counted() { --alive; }
	};
	int Counted::alive = 0;

	template <class T>
	bool is_aligned(const T* p)
	{
		return reinterpret_cast<uintptr_t>(p) % alignment_of<T>::value == 0;
	}

	struct Mixed { char c; double d; char e; };
}

TEST(raw_storage_is_aligned_for_common_types)
{
	RawStorage<char> c;
	RawStorage<short> s;
	RawStorage<int> i;
	RawStorage<double> d;
	RawStorage<long double> ld;
	RawStorage<Mixed> m;
	RawStorage<void*> p;
	CHECK(is_aligned(c.ptr()));
	CHECK(is_aligned(s.ptr()));
	CHECK(is_aligned(i.ptr()));
	CHECK(is_aligned(d.ptr()));
	CHECK(is_aligned(ld.ptr()));
	CHECK(is_aligned(m.ptr()));
	CHECK(is_aligned(p.ptr()));
}

TEST(raw_storage_construct_and_destroy_run_constructors)
{
	{
		RawStorage<Counted> slot;
		CHECK_EQ(Counted::alive, 0);
		slot.construct(Counted(5));
		CHECK_EQ(Counted::alive, 1);
		CHECK_EQ(slot.ptr()->v, 5);
		slot.destroy();
		CHECK_EQ(Counted::alive, 0);
	}
	CHECK_EQ(Counted::alive, 0);
}

TEST(raw_storage_does_not_inflate_size)
{
	/* Slot of a small type must not be padded to 16 bytes. */
	CHECK_EQ(sizeof(RawStorage<int>), sizeof(int));
	CHECK_EQ(sizeof(RawStorage<char>), sizeof(char));
}
