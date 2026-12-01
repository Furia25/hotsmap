/*
 * Differential fuzzing: random operation sequences are applied to a HashMap
 * and to std::map, and the two are compared. Several hashers (good, awful,
 * constant, strided) exercise probe chains, tombstones and wrap-around.
 */

#include "common.hpp"

#include <map>
#include <stdint.h>

using hotsmap::HashMap;

namespace
{
	class Rng
	{
	public:
		explicit Rng(uint32_t seed) : state_(seed) {}
		uint32_t next()
		{
			state_ = state_ * 1664525u + 1013904223u;
			return state_ >> 8;
		}
		int below(int n) { return static_cast<int>(next() % static_cast<uint32_t>(n)); }
	private:
		uint32_t state_;
	};

	struct GoodHash		{ std::size_t operator()(int k) const { return static_cast<std::size_t>(k); } };
	struct FewBuckets	{ std::size_t operator()(int k) const { return static_cast<std::size_t>(k) & 7u; } };
	struct Constant		{ std::size_t operator()(int)   const { return 12345; } };
	struct Strided		{ std::size_t operator()(int k) const { return static_cast<std::size_t>(k) * 4096u; } };

	template <class M>
	bool equal_to_reference(const M& m, const std::map<int, int>& ref)
	{
		if (m.size() != ref.size() || m.empty() != ref.empty())
			return false;
		std::size_t seen = 0;
		for (typename M::const_iterator it = m.begin(); it != m.end(); ++it, ++seen)
		{
			std::map<int, int>::const_iterator r = ref.find(it->first);
			if (r == ref.end() || r->second != it->second)
				return false;
		}
		if (seen != ref.size())
			return false;
		for (std::map<int, int>::const_iterator r = ref.begin(); r != ref.end(); ++r)
		{
			if (!m.contains(r->first) || m.at(r->first) != r->second)
				return false;
		}
		return m.check_invariants();
	}

	template <class Hasher>
	void fuzz(uint32_t seed, int steps, int key_range)
	{
		typedef HashMap<int, int, Hasher> M;
		M					m;
		std::map<int, int>	ref;
		Rng					rng(seed);

		for (int step = 0; step < steps; ++step)
		{
			const int op = rng.below(100);
			const int key = rng.below(key_range);
			const int val = rng.below(1000);

			if (op < 20)
			{
				const bool inserted = m.insert(std::make_pair(key, val)).second;
				const bool expected = ref.insert(std::make_pair(key, val)).second;
				CHECK_EQ(inserted, expected);
			}
			else if (op < 35)
			{
				const bool inserted = m.insert_or_assign(key, val).second;
				const bool expected = ref.find(key) == ref.end();
				ref[key] = val;
				CHECK_EQ(inserted, expected);
			}
			else if (op < 45)
			{
				m[key] += val;
				ref[key] += val;
			}
			else if (op < 62)
				CHECK_EQ(m.erase(key), ref.erase(key));
			else if (op < 68)
			{
				typename M::iterator it = m.find(key);
				if (it != m.end())
				{
					it = m.erase(it);
					ref.erase(key);
					if (it != m.end())
						CHECK(ref.find(it->first) != ref.end());
				}
			}
			else if (op < 82)
			{
				CHECK_EQ(m.contains(key), ref.find(key) != ref.end());
				CHECK_EQ(m.count(key), ref.count(key));
				if (ref.find(key) != ref.end())
					CHECK_EQ(m.at(key), ref[key]);
				CHECK_EQ(m.get_or(key, -1), ref.find(key) == ref.end() ? -1 : ref[key]);
			}
			else if (op == 82)
				m.reserve(static_cast<std::size_t>(rng.below(200)));
			else if (op == 83)
				m.rehash(static_cast<std::size_t>(rng.below(300)));
			else if (op == 84)
				m.shrink_to_fit();
			else if (op == 85 && rng.below(8) == 0)
			{
				m.clear();
				ref.clear();
			}
			else if (op == 86)
			{
				M copy(m);
				CHECK(copy == m);
				m.clear();
				m = copy;
			}
			else if (op == 87)
			{
				M other;
				other.swap(m);
				m.swap(other);
			}
			else if (op == 88)
			{
				m.max_load_factor(rng.below(2) ? 0.5f : 0.8f);
			}

			if (step % 16 == 0)
				CHECK(equal_to_reference(m, ref));
		}
		CHECK(equal_to_reference(m, ref));
	}
}

TEST(fuzz_good_hash_small_key_range)		{ fuzz<GoodHash>(1, 20000, 40); }
TEST(fuzz_good_hash_large_key_range)		{ fuzz<GoodHash>(2, 20000, 3000); }
TEST(fuzz_few_buckets_hash)					{ fuzz<FewBuckets>(3, 15000, 200); }
TEST(fuzz_constant_hash)					{ fuzz<Constant>(4, 6000, 60); }
TEST(fuzz_strided_hash)						{ fuzz<Strided>(5, 15000, 500); }
TEST(fuzz_many_seeds)
{
	for (uint32_t seed = 100; seed < 130; ++seed)
		fuzz<GoodHash>(seed, 1500, 25 + static_cast<int>(seed % 50));
}
