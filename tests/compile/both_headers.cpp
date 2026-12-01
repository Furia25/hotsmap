/* Compile-only check: the single header and the multi-header tree must be
 * interchangeable, in either order, even when both are reachable. */
#include <hotsmap/hotsmap.hpp>
#include "hotsmap.hpp"
#include <hotsmap/hashmap.hpp>

int main()
{
	hotsmap::HashMap<int, int> m;
	m[1] = 2;
	return m.at(1) == 2 ? 0 : 1;
}
