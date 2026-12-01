#include "common.hpp"

#include <string>
#include <map>
#include <vector>
#include <cstring>

using hotsmap::HashMap;

/* C++98 forbids local types as template arguments, hence namespace scope. */
struct ConstantHash { std::size_t operator()(int) const { return 42; } };

typedef HashMap<int, int>				IntMap;
typedef HashMap<std::string, int>		StrMap;

/* ---------------------------------------------------------------------- */
/* Construction                                                            */
/* ---------------------------------------------------------------------- */

TEST(default_map_is_empty_and_allocates_nothing)
{
	IntMap m;
	CHECK(m.empty());
	CHECK_EQ(m.size(), 0u);
	CHECK_EQ(m.capacity(), 0u);
	CHECK(m.begin() == m.end());
	CHECK(m.find(1) == m.end());
	CHECK(!m.contains(1));
	CHECK_EQ(m.count(1), 0u);
	CHECK_EQ(m.erase(1), 0u);
	CHECK(m.check_invariants());
}

TEST(explicit_capacity_is_rounded_to_a_power_of_two)
{
	CHECK_EQ(IntMap(1).capacity(), 8u);	/* never below the minimum */
	CHECK_EQ(IntMap(16).capacity(), 16u);	/* exact powers are kept */
	CHECK_EQ(IntMap(17).capacity(), 32u);
	CHECK_EQ(IntMap(100).capacity(), 128u);
	CHECK_EQ(IntMap(0).capacity(), 0u);
}

TEST(invalid_parameters_throw_without_leaking)
{
	CHECK_THROWS(IntMap(16, 0.0f), std::invalid_argument);
	CHECK_THROWS(IntMap(16, 1.0f), std::invalid_argument);
	CHECK_THROWS(IntMap(16, -0.5f), std::invalid_argument);
	CHECK_THROWS(IntMap(16, 0.5f, 1.0f), std::invalid_argument);
	CHECK_THROWS(IntMap(16, 0.5f, 0.5f), std::invalid_argument);
	IntMap m;
	CHECK_THROWS(m.max_load_factor(1.5f), std::invalid_argument);
	CHECK_NOTHROW(m.max_load_factor(0.5f));
	CHECK_EQ(m.max_load_factor(), 0.5f);
}

TEST(range_constructor)
{
	std::map<int, int> src;
	for (int i = 0; i < 50; ++i)
		src[i] = i * i;
	IntMap m(src.begin(), src.end());
	CHECK_EQ(m.size(), 50u);
	for (int i = 0; i < 50; ++i)
		CHECK_EQ(m.at(i), i * i);
	CHECK(m.check_invariants());
}

/* ---------------------------------------------------------------------- */
/* Insertion and lookup                                                    */
/* ---------------------------------------------------------------------- */

TEST(insert_does_not_overwrite)
{
	IntMap m;
	std::pair<IntMap::iterator, bool> r = m.insert(std::make_pair(1, 10));
	CHECK(r.second);
	CHECK_EQ(r.first->second, 10);
	r = m.insert(std::make_pair(1, 99));
	CHECK(!r.second);
	CHECK_EQ(r.first->second, 10);
	CHECK_EQ(m.size(), 1u);
}

TEST(insert_or_assign_overwrites)
{
	IntMap m;
	CHECK(m.insert_or_assign(1, 10).second);
	std::pair<IntMap::iterator, bool> r = m.insert_or_assign(1, 99);
	CHECK(!r.second);
	CHECK_EQ(r.first->second, 99);
	CHECK_EQ(m.at(1), 99);
	CHECK_EQ(m.size(), 1u);
}

TEST(operator_brackets_default_constructs_and_updates)
{
	IntMap m;
	CHECK_EQ(m[5], 0);			/* value-initialised */
	CHECK_EQ(m.size(), 1u);
	m[5] = 7;
	m[5] += 3;
	CHECK_EQ(m[5], 10);
	CHECK_EQ(m.size(), 1u);

	StrMap words;
	const char* text[] = { "a", "b", "a", "c", "a", "b" };
	for (std::size_t i = 0; i < 6; ++i)
		++words[text[i]];
	CHECK_EQ(words["a"], 3);
	CHECK_EQ(words["b"], 2);
	CHECK_EQ(words["c"], 1);
}

TEST(at_throws_out_of_range_when_missing)
{
	IntMap m;
	m[1] = 1;
	CHECK_EQ(m.at(1), 1);
	CHECK_THROWS(m.at(2), std::out_of_range);
	const IntMap& cm = m;
	CHECK_THROWS(cm.at(2), std::out_of_range);
	CHECK_EQ(cm.at(1), 1);
	IntMap empty;
	CHECK_THROWS(empty.at(0), std::out_of_range);
}

TEST(get_or_returns_a_copy_or_the_fallback)
{
	IntMap m;
	m[1] = 11;
	CHECK_EQ(m.get_or(1, -1), 11);
	CHECK_EQ(m.get_or(2, -1), -1);
}

TEST(find_count_contains_equal_range)
{
	IntMap m;
	m[3] = 30;
	CHECK(m.find(3) != m.end());
	CHECK_EQ(m.find(3)->second, 30);
	CHECK(m.find(4) == m.end());
	CHECK_EQ(m.count(3), 1u);
	CHECK_EQ(m.count(4), 0u);
	CHECK(m.contains(3));
	CHECK(m.contain(3));	/* legacy alias */
	std::pair<IntMap::iterator, IntMap::iterator> r = m.equal_range(3);
	CHECK(r.first != r.second);
	CHECK(++r.first == r.second);
	r = m.equal_range(99);
	CHECK(r.first == m.end() && r.second == m.end());
}

TEST(growth_doubles_the_capacity_by_default)
{
	IntMap m;
	std::size_t last = 0;
	int growths = 0;
	for (int i = 0; i < 5000; ++i)
	{
		m[i] = i;
		if (m.capacity() != last)
		{
			if (last != 0)
			{
				CHECK_EQ(m.capacity(), last * 2);	/* not 4x */
				++growths;
			}
			else
				CHECK_EQ(m.capacity(), 16u);
			last = m.capacity();
		}
	}
	CHECK(growths >= 5);
	/* ~0.65 max load: capacity stays within 2x of what the elements need. */
	CHECK(m.load_factor() > 0.3f);
}

TEST(growth_factor_is_rounded_up_to_a_power_of_two)
{
	HashMap<int, int> m(16, 0.65f, 3.0f);		/* 3x -> 4x */
	for (int i = 0; i < 11; ++i)
		m[i] = i;
	CHECK_EQ(m.capacity(), 64u);
	HashMap<int, int> n(16, 0.65f, 1.1f);		/* 1.1x -> still strictly larger: 2x */
	for (int i = 0; i < 11; ++i)
		n[i] = i;
	CHECK_EQ(n.capacity(), 32u);
}

TEST(growth_keeps_every_element)
{
	IntMap m;
	for (int i = 0; i < 10000; ++i)
		m[i] = i * 3;
	CHECK_EQ(m.size(), 10000u);
	for (int i = 0; i < 10000; ++i)
		CHECK_EQ(m.at(i), i * 3);
	CHECK(m.load_factor() <= m.max_load_factor());
	CHECK(m.check_invariants());
}

TEST(strided_keys_do_not_degrade)
{
	/* Keys that are multiples of a large power of two used to alias onto the
	 * same few slots with a low-bits mask and a plain multiplicative hash. */
	IntMap m;
	for (int i = 0; i < 5000; ++i)
		m[i * 4096] = i;
	for (int i = 0; i < 5000; ++i)
		CHECK_EQ(m.at(i * 4096), i);
	CHECK(m.check_invariants());
}

TEST(string_and_pair_keys)
{
	StrMap s;
	s["alpha"] = 1;
	s["beta"] = 2;
	CHECK_EQ(s.at("alpha"), 1);
	CHECK(!s.contains("gamma"));

	HashMap<std::pair<int, int>, std::string> grid;
	grid[std::make_pair(1, 2)] = "a";
	grid[std::make_pair(2, 1)] = "b";
	CHECK_EQ(grid.at(std::make_pair(1, 2)), "a");
	CHECK_EQ(grid.at(std::make_pair(2, 1)), "b");
	CHECK(!grid.contains(std::make_pair(3, 3)));
}

TEST(c_string_keys_by_content)
{
	HashMap<const char*, int, hotsmap::CStringHash, hotsmap::CStringEqual> m;
	char a[] = "key";
	char b[] = "key";
	m[a] = 1;
	CHECK(m.contains(b));	/* different pointer, same content */
	m[b] = 2;
	CHECK_EQ(m.size(), 1u);
	CHECK_EQ(m.at("key"), 2);
}

/* ---------------------------------------------------------------------- */
/* Erase                                                                   */
/* ---------------------------------------------------------------------- */

TEST(erase_by_key)
{
	IntMap m;
	for (int i = 0; i < 100; ++i)
		m[i] = i;
	CHECK_EQ(m.erase(50), 1u);
	CHECK_EQ(m.erase(50), 0u);
	CHECK(!m.contains(50));
	CHECK_EQ(m.size(), 99u);
	for (int i = 0; i < 100; ++i)
		CHECK_EQ(m.contains(i), i != 50);
	CHECK(m.check_invariants());
}

TEST(erase_by_iterator_returns_next_valid_iterator)
{
	IntMap m;
	for (int i = 0; i < 200; ++i)
		m[i] = i;
	/* erase every even key while iterating */
	for (IntMap::iterator it = m.begin(); it != m.end();)
	{
		if (it->first % 2 == 0)
			it = m.erase(it);
		else
			++it;
	}
	CHECK_EQ(m.size(), 100u);
	for (int i = 0; i < 200; ++i)
		CHECK_EQ(m.contains(i), i % 2 != 0);
	CHECK(m.check_invariants());
}

TEST(erase_range_and_clear_via_erase)
{
	IntMap m;
	for (int i = 0; i < 64; ++i)
		m[i] = i;
	IntMap::iterator r = m.erase(m.begin(), m.end());
	CHECK(r == m.end());
	CHECK(m.empty());
	CHECK(m.check_invariants());

	for (int i = 0; i < 64; ++i)
		m[i] = i;
	IntMap::iterator first = m.begin();
	IntMap::iterator last = first;
	for (int i = 0; i < 10; ++i)
		++last;
	m.erase(first, last);
	CHECK_EQ(m.size(), 54u);
	CHECK(m.check_invariants());
}

TEST(erase_then_reinsert_reuses_slots)
{
	IntMap m(64);
	for (int round = 0; round < 50; ++round)
	{
		for (int i = 0; i < 30; ++i)
			m[i + round * 1000] = i;
		for (int i = 0; i < 30; ++i)
			CHECK_EQ(m.erase(i + round * 1000), 1u);
	}
	CHECK(m.empty());
	CHECK(m.check_invariants());
	/* Churn must not make the table grow without bound. */
	CHECK(m.capacity() <= 128u);
}

TEST(colliding_keys_survive_erasure_of_chain_members)
{
	/* A hasher that sends everything to the same slot builds one long probe
	 * chain: erasing in the middle must not hide the keys after it. */
	HashMap<int, int, ConstantHash> m;
	for (int i = 0; i < 40; ++i)
		m[i] = i;
	for (int i = 0; i < 40; i += 3)
		m.erase(i);
	for (int i = 0; i < 40; ++i)
		CHECK_EQ(m.contains(i), i % 3 != 0);
	CHECK(m.check_invariants());
}

/* ---------------------------------------------------------------------- */
/* Capacity management                                                     */
/* ---------------------------------------------------------------------- */

TEST(clear_keeps_capacity_and_allows_reuse)
{
	IntMap m;
	for (int i = 0; i < 1000; ++i)
		m[i] = i;
	const std::size_t cap = m.capacity();
	m.clear();
	CHECK(m.empty());
	CHECK_EQ(m.capacity(), cap);
	CHECK(m.begin() == m.end());
	CHECK(!m.contains(5));
	m[5] = 1;
	CHECK_EQ(m.at(5), 1);
	CHECK(m.check_invariants());
}

TEST(reserve_prevents_rehash)
{
	IntMap m;
	m.reserve(1000);
	const std::size_t cap = m.capacity();
	CHECK(cap >= 1000);
	IntMap::iterator first;
	m[0] = 0;
	first = m.begin();
	const int* addr = &first->second;
	for (int i = 1; i < 1000; ++i)
		m[i] = i;
	CHECK_EQ(m.capacity(), cap);
	CHECK(&m.at(0) == addr);	/* nothing moved */
	CHECK(m.check_invariants());
}

TEST(reserve_after_erasures_still_prevents_rehash)
{
	IntMap m;
	for (int i = 0; i < 500; ++i)
		m[i] = i;
	for (int i = 0; i < 500; i += 2)
		m.erase(i);
	m.reserve(600);
	const std::size_t cap = m.capacity();
	const int* addr = &m.at(1);
	for (int i = 1000; i < 1000 + 350; ++i)
		m[i] = i;
	CHECK_EQ(m.capacity(), cap);
	CHECK(&m.at(1) == addr);
	CHECK(m.check_invariants());
}

TEST(rehash_and_shrink_to_fit)
{
	IntMap m;
	for (int i = 0; i < 1000; ++i)
		m[i] = i;
	for (int i = 10; i < 1000; ++i)
		m.erase(i);
	const std::size_t before = m.capacity();
	m.shrink_to_fit();
	CHECK(m.capacity() < before);
	CHECK_EQ(m.size(), 10u);
	for (int i = 0; i < 10; ++i)
		CHECK_EQ(m.at(i), i);
	CHECK(m.check_invariants());

	m.rehash(4096);
	CHECK_EQ(m.capacity(), 4096u);
	CHECK(m.check_invariants());
	m.rehash(1);	/* never below what size() needs */
	CHECK(m.capacity() >= 16u);
	for (int i = 0; i < 10; ++i)
		CHECK_EQ(m.at(i), i);

	m.clear();
	m.shrink_to_fit();
	CHECK_EQ(m.capacity(), 0u);
	CHECK(m.check_invariants());
}

TEST(lowering_max_load_factor_is_safe)
{
	IntMap m;
	for (int i = 0; i < 100; ++i)
		m[i] = i;
	m.max_load_factor(0.1f);
	CHECK(m.check_invariants());
	m[1000] = 1;	/* triggers the necessary growth */
	CHECK(m.check_invariants());
	for (int i = 0; i < 100; ++i)
		CHECK_EQ(m.at(i), i);
	CHECK(m.load_factor() <= 0.1f + 0.001f);
}

/* ---------------------------------------------------------------------- */
/* Copy, assignment, swap, comparison                                      */
/* ---------------------------------------------------------------------- */

TEST(copy_is_deep_and_independent)
{
	StrMap a;
	for (int i = 0; i < 300; ++i)
		a[std::string("k") + static_cast<char>('a' + i % 26) + static_cast<char>('0' + i % 10)] = i;
	for (int i = 0; i < 50; ++i)
		a.erase(std::string("k") + static_cast<char>('a' + i % 26) + static_cast<char>('0' + i % 10));
	StrMap b(a);
	CHECK(a == b);
	CHECK(b.check_invariants());
	b["extra"] = 1;
	CHECK(a != b);
	CHECK(!a.contains("extra"));
	a.clear();
	CHECK(!b.empty());
}

TEST(assignment_replaces_content_and_handles_self_assignment)
{
	IntMap a, b;
	for (int i = 0; i < 10; ++i)
		a[i] = i;
	for (int i = 100; i < 200; ++i)
		b[i] = i;
	b = a;
	CHECK(a == b);
	CHECK_EQ(b.size(), 10u);
	CHECK(!b.contains(150));
	IntMap& alias = b;
	b = alias;	/* self-assignment */
	CHECK(a == b);
	IntMap empty;
	b = empty;
	CHECK(b.empty());
	CHECK(b.check_invariants());
}

TEST(swap_exchanges_everything)
{
	IntMap a, b;
	a[1] = 1;
	for (int i = 0; i < 100; ++i)
		b[i] = -i;
	a.swap(b);
	CHECK_EQ(a.size(), 100u);
	CHECK_EQ(b.size(), 1u);
	CHECK_EQ(b.at(1), 1);
	swap(a, b);
	CHECK_EQ(a.size(), 1u);
	CHECK_EQ(b.size(), 100u);
	CHECK(a.check_invariants() && b.check_invariants());
}

TEST(equality_ignores_insertion_order_and_capacity)
{
	IntMap a, b(1024);
	for (int i = 0; i < 100; ++i)
		a[i] = i;
	for (int i = 99; i >= 0; --i)
		b[i] = i;
	CHECK(a == b);
	b[50] = -1;
	CHECK(a != b);
	b[50] = 50;
	b[500] = 5;
	CHECK(a != b);	/* different sizes */
	IntMap c;
	c[1] = 1;
	IntMap d;
	d[2] = 1;
	CHECK(c != d);	/* same size, different keys */
}

/* ---------------------------------------------------------------------- */
/* Iterators                                                               */
/* ---------------------------------------------------------------------- */

TEST(iteration_visits_each_element_once)
{
	IntMap m;
	for (int i = 0; i < 500; ++i)
		m[i] = i + 1;
	std::vector<bool> seen(500, false);
	std::size_t n = 0;
	for (IntMap::iterator it = m.begin(); it != m.end(); ++it)
	{
		CHECK_EQ(it->second, it->first + 1);
		CHECK(!seen[static_cast<std::size_t>(it->first)]);
		seen[static_cast<std::size_t>(it->first)] = true;
		++n;
	}
	CHECK_EQ(n, 500u);
}

TEST(iterator_post_increment_and_mutation_of_values)
{
	IntMap m;
	m[1] = 1;
	m[2] = 2;
	for (IntMap::iterator it = m.begin(); it != m.end(); it++)
		it->second *= 10;
	CHECK_EQ(m.at(1), 10);
	CHECK_EQ(m.at(2), 20);
}

TEST(const_iteration_and_conversion)
{
	IntMap m;
	for (int i = 0; i < 20; ++i)
		m[i] = i;
	const IntMap& cm = m;
	int sum = 0;
	for (IntMap::const_iterator it = cm.begin(); it != cm.end(); ++it)
		sum += it->second;
	CHECK_EQ(sum, 190);

	IntMap::const_iterator c = m.begin();		/* iterator -> const_iterator */
	IntMap::iterator i = m.begin();
	CHECK(c == i);					/* mixed comparison */
	CHECK(i == c);
	CHECK(!(c != i));
	CHECK(m.cbegin() == m.begin());
	CHECK(m.cend() == m.end());
	m.erase(c);						/* erase through a const_iterator */
	CHECK_EQ(m.size(), 19u);
}

TEST(keys_are_const)
{
	/* value_type is pair<const Key, Value>: the key cannot be modified. */
	CHECK(sizeof(IntMap::value_type) == sizeof(std::pair<const int, int>));
	IntMap::value_type v(1, 2);
	(void)v;
}

/* ---------------------------------------------------------------------- */
/* Aliasing                                                                */
/* ---------------------------------------------------------------------- */

TEST(inserting_an_element_of_the_map_itself_is_safe)
{
	IntMap m;
	for (int i = 0; i < 12; ++i)
		m[i] = i;			/* right at a growth boundary */
	for (int i = 0; i < 200; ++i)
	{
		IntMap::iterator it = m.find(i % 12);
		m.insert_or_assign(1000 + i, it->second);	/* value aliases storage */
	}
	for (int i = 0; i < 200; ++i)
		CHECK_EQ(m.at(1000 + i), i % 12);
	CHECK(m.check_invariants());
}

TEST(operator_brackets_with_a_key_living_in_the_map)
{
	StrMap m;
	for (int i = 0; i < 100; ++i)
		m[std::string(1, static_cast<char>('A' + i % 26)) + static_cast<char>('0' + i / 26)] = i;
	for (StrMap::iterator it = m.begin(); it != m.end(); ++it)
		CHECK_EQ(&m[it->first], &it->second);
	CHECK(m.check_invariants());
}

/* ---------------------------------------------------------------------- */
/* C++11 extras                                                            */
/* ---------------------------------------------------------------------- */

#if HOTSMAP_CXX11
TEST(cxx11_move_and_initializer_list)
{
	IntMap a = { {1, 10}, {2, 20}, {3, 30} };
	CHECK_EQ(a.size(), 3u);
	CHECK_EQ(a.at(2), 20);

	IntMap b(std::move(a));
	CHECK_EQ(b.size(), 3u);
	CHECK(a.empty());
	CHECK(a.check_invariants());
	a[1] = 1;			/* moved-from map stays usable */
	CHECK_EQ(a.size(), 1u);

	IntMap c;
	c = std::move(b);
	CHECK_EQ(c.at(3), 30);
	CHECK(b.empty());

	std::vector<IntMap> v;
	for (int i = 0; i < 20; ++i)
	{
		IntMap tmp;
		tmp[i] = i;
		v.push_back(std::move(tmp));
	}
	for (int i = 0; i < 20; ++i)
		CHECK_EQ(v[static_cast<std::size_t>(i)].at(i), i);
	CHECK(std::is_nothrow_move_constructible<IntMap>::value);
}
#endif
