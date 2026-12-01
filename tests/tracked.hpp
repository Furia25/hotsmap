/*
 * Instrumented value type: counts live instances (leak detection) and can be
 * told to throw from its copy constructor / assignment after N operations
 * (exception-safety tests).
 */

#ifndef HOTSMAP_TESTS_TRACKED_HPP
# define HOTSMAP_TESTS_TRACKED_HPP

# include <stdexcept>

struct Tracked
{
	static int	alive;
	static int	throw_countdown;	/* <0: never throw; 0: throw now; n: after n ops */

	int	v;

	static void maybe_throw()
	{
		if (throw_countdown < 0)
			return;
		if (throw_countdown == 0)
			throw std::runtime_error("Tracked: injected failure");
		--throw_countdown;
	}

	Tracked() : v(0)					{ ++alive; }
	explicit Tracked(int x) : v(x)		{ ++alive; }
	Tracked(const Tracked& o) : v(0)	{ maybe_throw(); v = o.v; ++alive; }
	~Tracked()							{ --alive; }

	Tracked& operator=(const Tracked& o)
	{
		maybe_throw();
		v = o.v;
		return *this;
	}

	bool operator==(const Tracked& o) const { return v == o.v; }
};

#endif
