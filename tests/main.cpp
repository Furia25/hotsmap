#include "test.hpp"

int main()
{
	const std::vector<test::Case>& cases = test::registry();
	int failed_cases = 0;

	for (std::size_t i = 0; i < cases.size(); ++i)
	{
		const int before = test::failures();
		cases[i].fn();
		const bool ok = (test::failures() == before);
		std::printf("[%s] %s\n", ok ? " ok " : "FAIL", cases[i].name);
		if (!ok)
			++failed_cases;
	}
	std::printf("\n%d test(s), %d failed, %d failed check(s)\n",
		static_cast<int>(cases.size()), failed_cases, test::failures());
	return failed_cases == 0 ? 0 : 1;
}
