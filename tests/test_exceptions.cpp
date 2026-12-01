#include "common.hpp"
#include "tracked.hpp"

#include <map>
#include <vector>

using hotsmap::HashMap;

typedef HashMap<int, Tracked> TMap;

namespace
{
	/* Hasher that can be told to throw after N calls. */
	struct ThrowingHash
	{
		static int countdown;
		std::size_t operator()(int k) const
		{
			if (countdown == 0)
				throw std::runtime_error("hash failure");
			if (countdown > 0)
				--countdown;
			return static_cast<std::size_t>(k);
		}
	};
	int ThrowingHash::countdown = -1;

	struct TrackedHash
	{
		std::size_t operator()(const Tracked& t) const { return static_cast<std::size_t>(t.v); }
	};

	void fill(TMap& m, int n)
	{
		for (int i = 0; i < n; ++i)
			m[i].v = i * 10;
	}

	bool same_content(const TMap& m, const std::map<int, int>& ref)
	{
		if (m.size() != ref.size())
			return false;
		for (std::map<int, int>::const_iterator it = ref.begin(); it != ref.end(); ++it)
		{
			TMap::const_iterator f = m.find(it->first);
			if (f == m.end() || f->second.v != it->second)
				return false;
		}
		return m.check_invariants();
	}

	std::map<int, int> snapshot(const TMap& m)
	{
		std::map<int, int> ref;
		for (TMap::const_iterator it = m.begin(); it != m.end(); ++it)
			ref[it->first] = it->second.v;
		return ref;
	}
}

TEST(no_leak_after_normal_use)
{
	const int base = Tracked::alive;
	{
		TMap m;
		fill(m, 500);
		for (int i = 0; i < 500; i += 3)
			m.erase(i);
		TMap copy(m);
		TMap other;
		other = copy;
		m.clear();
		other.shrink_to_fit();
	}
	CHECK_EQ(Tracked::alive, base);
}

TEST(insert_that_rehashes_is_strongly_exception_safe)
{
	int failures = 0, successes = 0;
	for (int k = 0; k < 40; ++k)
	{
		const int base = Tracked::alive;
		{
			TMap m;
			fill(m, 10);	/* exactly at the growth threshold of 16 slots */
			const std::map<int, int> before = snapshot(m);
			Tracked val(7);
			Tracked::throw_countdown = k;
			bool threw = false;
			try { m.insert_or_assign(100, val); }
			catch (const std::runtime_error&) { threw = true; }
			Tracked::throw_countdown = -1;
			if (threw)
			{
				++failures;
				CHECK(same_content(m, before));
				CHECK_EQ(Tracked::alive, base + 1 + 10);
			}
			else
			{
				++successes;
				CHECK_EQ(m.size(), 11u);
				CHECK_EQ(m.at(100).v, 7);
				CHECK(m.check_invariants());
			}
		}
		CHECK_EQ(Tracked::alive, base);
	}
	CHECK(failures > 0);
	CHECK(successes > 0);
}

TEST(operator_brackets_is_strongly_exception_safe)
{
	for (int k = 0; k < 40; ++k)
	{
		const int base = Tracked::alive;
		{
			TMap m;
			fill(m, 10);
			const std::map<int, int> before = snapshot(m);
			Tracked::throw_countdown = k;
			bool threw = false;
			try { m[500]; }
			catch (const std::runtime_error&) { threw = true; }
			Tracked::throw_countdown = -1;
			if (threw)
				CHECK(same_content(m, before));
			else
				CHECK(m.contains(500) && m.size() == 11u && m.check_invariants());
		}
		CHECK_EQ(Tracked::alive, base);
	}
}

TEST(copy_constructor_never_leaks)
{
	int failures = 0;
	for (int k = 0; k < 60; ++k)
	{
		TMap src;
		fill(src, 30);
		for (int i = 0; i < 30; i += 4)
			src.erase(i);
		const int base = Tracked::alive;
		Tracked::throw_countdown = k;
		bool threw = false;
		try { TMap copy(src); Tracked::throw_countdown = -1; CHECK(copy == src); }
		catch (const std::runtime_error&) { threw = true; ++failures; }
		Tracked::throw_countdown = -1;
		CHECK_EQ(Tracked::alive, base);
		(void)threw;
	}
	CHECK(failures > 0);
}

TEST(assignment_leaves_target_unchanged_on_failure)
{
	int failures = 0;
	for (int k = 0; k < 60; ++k)
	{
		TMap src, dst;
		fill(src, 40);
		fill(dst, 5);
		const std::map<int, int> before = snapshot(dst);
		const int base = Tracked::alive;
		Tracked::throw_countdown = k;
		bool threw = false;
		try { dst = src; }
		catch (const std::runtime_error&) { threw = true; ++failures; }
		Tracked::throw_countdown = -1;
		if (threw)
		{
			CHECK(same_content(dst, before));
			CHECK_EQ(Tracked::alive, base);
		}
		else
			CHECK(dst == src);
	}
	CHECK(failures > 0);
}

TEST(reserve_and_rehash_are_strongly_exception_safe)
{
	int failures = 0;
	for (int k = 0; k < 60; ++k)
	{
		TMap m;
		fill(m, 25);
		const std::map<int, int> before = snapshot(m);
		const int base = Tracked::alive;
		Tracked::throw_countdown = k;
		bool threw = false;
		try { m.reserve(500); m.rehash(2048); m.shrink_to_fit(); }
		catch (const std::runtime_error&) { threw = true; ++failures; }
		Tracked::throw_countdown = -1;
		CHECK(same_content(m, before));
		CHECK_EQ(Tracked::alive, base);
		(void)threw;
	}
	CHECK(failures > 0);
}

TEST(range_constructor_does_not_leak_when_a_copy_throws)
{
	std::vector<std::pair<int, Tracked> > src;
	for (int i = 0; i < 40; ++i)
		src.push_back(std::make_pair(i, Tracked(i)));
	int failures = 0;
	for (int k = 0; k < 120; ++k)
	{
		const int base = Tracked::alive;
		Tracked::throw_countdown = k;
		try { TMap m(src.begin(), src.end()); Tracked::throw_countdown = -1; CHECK_EQ(m.size(), 40u); }
		catch (const std::runtime_error&) { ++failures; }
		Tracked::throw_countdown = -1;
		CHECK_EQ(Tracked::alive, base);
	}
	CHECK(failures > 0);
}

TEST(throwing_hasher_leaves_the_map_unchanged)
{
	typedef HashMap<int, int, ThrowingHash> HMap;
	int failures = 0;
	for (int k = 0; k < 40; ++k)
	{
		HMap m;
		for (int i = 0; i < 10; ++i)
			m[i] = i;
		ThrowingHash::countdown = k;
		bool threw = false;
		try { m[100] = 1; m.reserve(1000); m.erase(3); }
		catch (const std::runtime_error&) { threw = true; ++failures; }
		ThrowingHash::countdown = -1;
		CHECK(m.check_invariants());
		for (int i = 0; i < 10; ++i)
			CHECK(m.contains(i) || (i == 3 && !threw));
	}
	CHECK(failures > 0);
}

TEST(tracked_keys_are_strongly_exception_safe_too)
{
	typedef HashMap<Tracked, int, TrackedHash> KMap;
	int failures = 0;
	for (int k = 0; k < 50; ++k)
	{
		const int base = Tracked::alive;
		{
			KMap m;
			for (int i = 0; i < 10; ++i)
				m[Tracked(i)] = i;
			Tracked key(1000);
			const std::size_t before = m.size();
			Tracked::throw_countdown = k;
			try { m[key] = 5; }
			catch (const std::runtime_error&) { ++failures; }
			Tracked::throw_countdown = -1;
			CHECK(m.check_invariants());
			CHECK(m.size() == before || m.size() == before + 1);
			for (int i = 0; i < 10; ++i)
				CHECK(m.contains(Tracked(i)));
		}
		CHECK_EQ(Tracked::alive, base);
	}
	CHECK(failures > 0);
}
