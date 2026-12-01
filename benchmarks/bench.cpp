/*
 * hotsmap vs std::unordered_map micro-benchmarks (needs C++11 for the std side).
 *
 *     make bench                      # or: g++ -std=c++11 -O2 -Iinclude benchmarks/bench.cpp
 *
 * Prints ns per operation (best of REPS runs; the minimum filters out noise
 * from other processes) and the hotsmap/std ratio: below 1.0 means hotsmap is
 * faster. Results depend heavily on the machine, compiler and cache sizes:
 * run it on yours.
 */

#include <hotsmap/hotsmap.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
	typedef std::vector<unsigned>	Keys;
	typedef hotsmap::HashMap<unsigned, int>	HMap;
	typedef std::unordered_map<unsigned, int>	SMap;
	typedef hotsmap::HashMap<std::string, int>	HStr;
	typedef std::unordered_map<std::string, int>	SStr;

	const int REPS = 9;
	volatile unsigned long long g_sink;

	double now_ns()
	{
		return std::chrono::duration<double, std::nano>(
			std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	template <class F>
	double best_ns(F f)
	{
		double best = 1e300;
		for (int i = 0; i < REPS; ++i)
		{
			const double t0 = now_ns();
			f();
			best = std::min(best, now_ns() - t0);
		}
		return best;
	}

	void row(const char* label, double hot, double stdv)
	{
		std::printf("  %-28s %9.1f %9.1f    %5.2fx\n", label, hot, stdv, hot / stdv);
	}

	/* ---- one scenario, written once for any map type --------------------- */

	template <class M, class K>
	double insert_ns(const std::vector<K>& keys, bool reserve)
	{
		return best_ns([&] {
			M m;
			if (reserve)
				m.reserve(keys.size());
			for (std::size_t i = 0; i < keys.size(); ++i)
				m.insert(std::make_pair(keys[i], static_cast<int>(i)));
			g_sink += m.size();
		}) / static_cast<double>(keys.size());
	}

	template <class M, class K>
	double find_ns(const std::vector<K>& keys, const std::vector<K>& probe)
	{
		M m;
		m.reserve(keys.size());
		for (std::size_t i = 0; i < keys.size(); ++i)
			m.insert(std::make_pair(keys[i], static_cast<int>(i)));
		const M& cm = m;
		const std::size_t loops = std::max<std::size_t>(1, 2000000 / probe.size());
		return best_ns([&] {
			unsigned long long acc = 0;
			for (std::size_t l = 0; l < loops; ++l)
				for (std::size_t i = 0; i < probe.size(); ++i)
				{
					typename M::const_iterator it = cm.find(probe[i]);
					acc += (it != cm.end()) ? static_cast<unsigned>(it->second) : 1u;
				}
			g_sink += acc;
		}) / static_cast<double>(loops * probe.size());
	}

	template <class M>
	double erase_ns(const Keys& keys, const Keys& order)
	{
		double best = 1e300;
		for (int r = 0; r < REPS; ++r)
		{
			M m;
			m.reserve(keys.size());
			for (std::size_t i = 0; i < keys.size(); ++i)
				m.insert(std::make_pair(keys[i], 1));
			const double t0 = now_ns();
			for (std::size_t i = 0; i < order.size(); ++i)
				m.erase(order[i]);
			best = std::min(best, now_ns() - t0);
			g_sink += m.size();
		}
		return best / static_cast<double>(order.size());
	}

	template <class M>
	double iterate_ns(const Keys& keys)
	{
		M m;
		for (std::size_t i = 0; i < keys.size(); ++i)
			m.insert(std::make_pair(keys[i], static_cast<int>(i)));
		const M& cm = m;
		const std::size_t loops = std::max<std::size_t>(1, 4000000 / keys.size());
		return best_ns([&] {
			unsigned long long acc = 0;
			for (std::size_t l = 0; l < loops; ++l)
				for (typename M::const_iterator it = cm.begin(); it != cm.end(); ++it)
					acc += static_cast<unsigned>(it->second);
			g_sink += acc;
		}) / static_cast<double>(loops * keys.size());
	}

	/* Sliding window: insert a new key, erase the oldest. Size stays ~n/2. */
	template <class M>
	double churn_ns(const Keys& keys, std::size_t n)
	{
		const std::size_t window = n / 2, ops = n * 4;
		return best_ns([&] {
			M m;
			for (std::size_t i = 0; i < window; ++i)
				m.insert(std::make_pair(keys[i], 1));
			for (std::size_t i = window; i < window + ops; ++i)
			{
				m.insert(std::make_pair(keys[i], 1));
				m.erase(keys[i - window]);
			}
			g_sink += m.size();
		}) / static_cast<double>(ops);
	}

	template <class M>
	double strided_ns(std::size_t n)
	{
		return best_ns([&] {
			M m;
			for (std::size_t i = 0; i < n; ++i)
				m.insert(std::make_pair(static_cast<unsigned>(i * 4096u), 1));
			unsigned long long acc = 0;
			for (std::size_t i = 0; i < n; ++i)
				acc += m.count(static_cast<unsigned>(i * 4096u));
			g_sink += acc;
		}) / static_cast<double>(2 * n);
	}

	void shuffle_keys(Keys& v, std::mt19937& g) { std::shuffle(v.begin(), v.end(), g); }

	void run(std::size_t n)
	{
		std::mt19937 g(12345);
		std::set<unsigned> seen;
		Keys all;
		while (all.size() < n * 2 + n * 5)
		{
			const unsigned x = static_cast<unsigned>(g());
			if (seen.insert(x).second)
				all.push_back(x);
		}
		Keys keys(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(n));
		Keys absent(all.begin() + static_cast<std::ptrdiff_t>(n), all.begin() + static_cast<std::ptrdiff_t>(2 * n));
		Keys churn_keys(all.begin() + static_cast<std::ptrdiff_t>(2 * n), all.end());
		Keys probe = keys, probe_miss = absent;
		shuffle_keys(probe, g);
		shuffle_keys(probe_miss, g);
		Keys seq(n);
		for (std::size_t i = 0; i < n; ++i)
			seq[i] = static_cast<unsigned>(i);
		Keys seq_probe = seq;
		shuffle_keys(seq_probe, g);

		std::printf("\nN = %lu          (ns/op)  hotsmap       std    ratio\n", static_cast<unsigned long>(n));
		row("insert, random keys", insert_ns<HMap>(keys, false), insert_ns<SMap>(keys, false));
		row("insert, reserve()", insert_ns<HMap>(keys, true), insert_ns<SMap>(keys, true));
		row("find, hit", find_ns<HMap>(keys, probe), find_ns<SMap>(keys, probe));
		row("find, miss", find_ns<HMap>(keys, probe_miss), find_ns<SMap>(keys, probe_miss));
		row("erase", erase_ns<HMap>(keys, probe), erase_ns<SMap>(keys, probe));
		row("iterate", iterate_ns<HMap>(keys), iterate_ns<SMap>(keys));
		row("churn (insert + erase)", churn_ns<HMap>(churn_keys, n), churn_ns<SMap>(churn_keys, n));
		row("insert, keys 0..N-1", insert_ns<HMap>(seq, false), insert_ns<SMap>(seq, false));
		row("find, keys 0..N-1", find_ns<HMap>(seq, seq_probe), find_ns<SMap>(seq, seq_probe));
		row("keys i*4096 (insert+find)", strided_ns<HMap>(n), strided_ns<SMap>(n));

		if (n <= 100000)
		{
			std::vector<std::string> skeys(n), sprobe;
			for (std::size_t i = 0; i < n; ++i)
			{
				char buf[48];
				std::snprintf(buf, sizeof(buf), "user_%u_name", keys[i]);
				skeys[i] = buf;
			}
			sprobe = skeys;
			std::shuffle(sprobe.begin(), sprobe.end(), g);
			row("string insert (~20 chars)", insert_ns<HStr>(skeys, false), insert_ns<SStr>(skeys, false));
			row("string insert, reserve()", insert_ns<HStr>(skeys, true), insert_ns<SStr>(skeys, true));
			row("string find, hit", find_ns<HStr>(skeys, sprobe), find_ns<SStr>(skeys, sprobe));
		}
	}
}

int main()
{
	std::printf("hotsmap %s vs std::unordered_map, best of %d runs\n", HOTSMAP_VERSION_STRING, REPS);
	run(1000);
	run(100000);
	run(1000000);
	return g_sink == 1 ? 1 : 0;
}
