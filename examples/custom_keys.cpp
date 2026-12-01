/* Custom key types: your own hasher, a Hash<> specialisation, an enum and
 * C strings compared by content. */

#include <hotsmap/hotsmap.hpp>

#include <cstdio>
#include <string>

struct Point
{
	int x, y;
	bool operator==(const Point& o) const { return x == o.x && y == o.y; }
};

/* 1) A hasher passed as the third template argument. */
struct PointHash
{
	std::size_t operator()(const Point& p) const
	{
		std::size_t seed = hotsmap::Hash<int>()(p.x);
		hotsmap::hash_combine(seed, hotsmap::Hash<int>()(p.y));
		return seed;
	}
};

/* 2) Or specialise hotsmap::Hash<T> so the default argument just works. */
struct Id { unsigned value; };

namespace hotsmap
{
	template <> struct Hash<Id>
	{
		std::size_t operator()(const Id& id) const { return Hash<unsigned>()(id.value); }
	};
}
/* A custom equality is the fourth template argument. */
struct IdEqual { bool operator()(const Id& a, const Id& b) const { return a.value == b.value; } };

/* 3) Enums: one line. */
enum Tile { GRASS, WATER, ROCK };
HOTSMAP_HASH_ENUM(Tile)

int main()
{
	hotsmap::HashMap<Point, std::string, PointHash> board;
	Point p = { 3, 4 };
	board[p] = "castle";
	std::printf("(3,4) = %s\n", board.at(p).c_str());

	hotsmap::HashMap<Id, int, hotsmap::Hash<Id>, IdEqual> owners;
	Id id = { 42 };
	owners[id] = 7;
	std::printf("owner of 42 = %d\n", owners.at(id));

	hotsmap::HashMap<Tile, int> counts;
	++counts[GRASS];
	++counts[GRASS];
	++counts[ROCK];
	std::printf("grass=%d rock=%d water=%d\n", counts[GRASS], counts[ROCK], counts.get_or(WATER, 0));

	/* Keys are pointers: they must outlive the map. */
	hotsmap::HashMap<const char*, int, hotsmap::CStringHash, hotsmap::CStringEqual> argv_like;
	char first[] = "hello";
	char second[] = "hello";			/* other buffer, same content */
	argv_like[first] = 1;
	argv_like[second] = 2;			/* same key */
	std::printf("entries=%lu value=%d\n",
		static_cast<unsigned long>(argv_like.size()), argv_like.at("hello"));
	return 0;
}
