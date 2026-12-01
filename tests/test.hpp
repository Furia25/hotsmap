/*
 * Minimal C++98 test harness (no dependency).
 *
 *   TEST(name) { CHECK(cond); CHECK_EQ(a, b); CHECK_THROWS(expr, std::out_of_range); }
 */

#ifndef HOTSMAP_TESTS_TEST_HPP
# define HOTSMAP_TESTS_TEST_HPP

# include <cstdio>
# include <vector>

namespace test
{

struct Case
{
	const char*	name;
	void		(*fn)();
};

inline std::vector<Case>& registry()
{
	static std::vector<Case> cases;
	return cases;
}

inline int& failures()
{
	static int count = 0;
	return count;
}

struct Registrar
{
	Registrar(const char* name, void (*fn)())
	{
		Case c = { name, fn };
		registry().push_back(c);
	}
};

inline void fail(const char* file, int line, const char* expr)
{
	std::printf("    FAILED %s:%d: %s\n", file, line, expr);
	++failures();
}

} /* namespace test */

# define TEST(name) \
	static void name(); \
	static ::test::Registrar registrar_##name(#name, &name); \
	static void name()

# define CHECK(cond) \
	do { if (!(cond)) ::test::fail(__FILE__, __LINE__, #cond); } while (0)

# define CHECK_EQ(a, b) CHECK((a) == (b))

# define CHECK_THROWS(expr, Exc) \
	do { \
		bool thrown_ = false; \
		try { expr; } catch (const Exc&) { thrown_ = true; } catch (...) {} \
		CHECK(thrown_); \
	} while (0)

# define CHECK_NOTHROW(expr) \
	do { \
		bool thrown_ = false; \
		try { expr; } catch (...) { thrown_ = true; } \
		CHECK(!thrown_); \
	} while (0)

#endif
