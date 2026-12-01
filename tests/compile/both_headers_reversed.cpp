#include "hotsmap.hpp"
#include <hotsmap/hotsmap.hpp>
#include <hotsmap/hash.hpp>

int main()
{
	hotsmap::HashMap<int, int> m;
	m[1] = 2;
	return m.at(1) == 2 ? 0 : 1;
}
