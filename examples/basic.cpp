/* Tour of the main API. Build: make examples (or see README). */

#include <hotsmap/hotsmap.hpp>

#include <cstdio>
#include <string>

typedef hotsmap::HashMap<std::string, int> Stock;

int main()
{
	Stock stock;

	/* operator[] inserts a default value when the key is new. */
	stock["apple"] = 12;
	stock["pear"] += 3;

	/* insert() never overwrites; insert_or_assign() does. */
	stock.insert(std::make_pair(std::string("apple"), 99));		/* ignored */
	stock.insert_or_assign("plum", 7);
	stock.insert_or_assign("plum", 8);							/* overwrites */

	/* Lookup without inserting. */
	Stock::iterator it = stock.find("pear");
	if (it != stock.end())
		std::printf("pear -> %d\n", it->second);
	std::printf("has kiwi? %s\n", stock.contains("kiwi") ? "yes" : "no");
	std::printf("kiwi (default 0): %d\n", stock.get_or("kiwi", 0));

	/* at() throws std::out_of_range for a missing key. */
	try { stock.at("kiwi"); }
	catch (const std::out_of_range& e) { std::printf("caught: %s\n", e.what()); }

	/* Iterate (order is unspecified), erasing while iterating. */
	for (Stock::iterator i = stock.begin(); i != stock.end();)
	{
		if (i->second < 5)
			i = stock.erase(i);
		else
			++i;
	}
	for (Stock::const_iterator i = stock.begin(); i != stock.end(); ++i)
		std::printf("%s = %d\n", i->first.c_str(), i->second);

	/* Capacity control: reserve before a bulk insertion. */
	Stock big;
	big.reserve(10000);
	for (int i = 0; i < 10000; ++i)
	{
		char name[32];
		std::sprintf(name, "item-%d", i);
		big[name] += i;
	}
	std::printf("size=%lu capacity=%lu load=%.2f\n",
		static_cast<unsigned long>(big.size()),
		static_cast<unsigned long>(big.capacity()), big.load_factor());
	return 0;
}
