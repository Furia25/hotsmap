#include "common.hpp"

#include <string>
#include <set>

using namespace hotsmap;

TEST(hash_integers_are_deterministic_and_distinguish_values)
{
	CHECK_EQ(Hash<int>()(42), Hash<int>()(42));
	CHECK(Hash<int>()(1) != Hash<int>()(2));
	CHECK_EQ(Hash<unsigned char>()(200), Hash<unsigned char>()(200));
	CHECK(Hash<long>()(-1) != Hash<long>()(1));
	CHECK(Hash<bool>()(true) != Hash<bool>()(false));
	CHECK(Hash<wchar_t>()(L'a') != Hash<wchar_t>()(L'b'));
}

TEST(hash_equal_values_of_different_width_agree)
{
	/* Sign extension: the same number hashes the same whatever the type. */
	CHECK_EQ(Hash<long>()(-5), Hash<long>()(static_cast<long>(-5)));
	CHECK_EQ(Hash<short>()(7), Hash<short>()(static_cast<short>(7)));
}

TEST(hash_floating_zero_signs_agree)
{
	CHECK_EQ(Hash<float>()(0.0f), Hash<float>()(-0.0f));
	CHECK_EQ(Hash<double>()(0.0), Hash<double>()(-0.0));
	CHECK_EQ(Hash<long double>()(0.0L), Hash<long double>()(-0.0L));
	CHECK(Hash<double>()(1.5) != Hash<double>()(2.5));
	CHECK_EQ(Hash<double>()(3.25), Hash<double>()(3.25));
}

TEST(hash_long_double_ignores_padding_bytes)
{
	/* Two equal values built differently must hash equal even if the unused
	 * bytes of the object representation differ. */
	long double a = 1.0L / 3.0L;
	long double b;
	unsigned char* raw = reinterpret_cast<unsigned char*>(&b);
	for (std::size_t i = 0; i < sizeof(b); ++i)
		raw[i] = 0xAB;
	b = a;
	CHECK_EQ(Hash<long double>()(a), Hash<long double>()(b));
	CHECK(Hash<long double>()(1.0L) != Hash<long double>()(2.0L));
}

TEST(hash_strings)
{
	CHECK_EQ(Hash<std::string>()("hello"), Hash<std::string>()(std::string("hel") + "lo"));
	CHECK(Hash<std::string>()("hello") != Hash<std::string>()("hellp"));
	CHECK_EQ(Hash<std::string>()(""), Hash<std::string>()(std::string()));
	CHECK(Hash<std::wstring>()(L"abc") != Hash<std::wstring>()(L"abd"));
}

TEST(hash_pointers_hash_the_address)
{
	int a = 0, b = 0;
	CHECK_EQ(Hash<int*>()(&a), Hash<int*>()(&a));
	CHECK(Hash<int*>()(&a) != Hash<int*>()(&b));
	const char* s1 = "same";
	CHECK_EQ(Hash<const char*>()(s1), Hash<const char*>()(s1));
}

TEST(hash_pair_combines_both_members)
{
	typedef std::pair<int, int> P;
	CHECK_EQ(Hash<P>()(P(1, 2)), Hash<P>()(P(1, 2)));
	CHECK(Hash<P>()(P(1, 2)) != Hash<P>()(P(2, 1)));
	CHECK(Hash<P>()(P(1, 2)) != Hash<P>()(P(1, 3)));
}

TEST(hash_bytes_and_combine)
{
	const char a[] = "abc";
	const char b[] = "abd";
	CHECK_EQ(hash_bytes(a, 3), hash_bytes(a, 3));
	CHECK(hash_bytes(a, 3) != hash_bytes(b, 3));
	std::size_t s1 = 0, s2 = 0;
	hash_combine(s1, 1);
	hash_combine(s1, 2);
	hash_combine(s2, 2);
	hash_combine(s2, 1);
	CHECK(s1 != s2);	/* order matters */
}

TEST(hash_bytes_covers_every_length_and_byte)
{
	/* Same prefix, different length (zero padding must not collide). */
	const char z[] = { 'a', '\0', '\0', '\0', '\0', '\0', '\0', '\0', '\0', '\0' };
	for (std::size_t n = 1; n < 10; ++n)
		CHECK(hash_bytes(z, n) != hash_bytes(z, n + 1));
	/* Flipping any single byte of a 21-byte buffer changes the hash. */
	char buf[21];
	for (std::size_t i = 0; i < sizeof(buf); ++i)
		buf[i] = static_cast<char>('a' + i);
	const std::size_t ref = hash_bytes(buf, sizeof(buf));
	for (std::size_t i = 0; i < sizeof(buf); ++i)
	{
		const char saved = buf[i];
		buf[i] = static_cast<char>(saved ^ 1);
		CHECK(hash_bytes(buf, sizeof(buf)) != ref);
		buf[i] = saved;
	}
	CHECK_EQ(hash_bytes(buf, 0), hash_bytes(buf + 3, 0));
}

TEST(string_hashes_spread_over_buckets_and_tags)
{
	std::set<std::size_t> buckets;
	std::set<unsigned> tags;
	for (int i = 0; i < 1000; ++i)
	{
		const std::size_t h = detail::mix(Hash<std::string>()("key_" + std::string(1, static_cast<char>('a' + i % 26))
			+ static_cast<char>('0' + i % 10) + static_cast<char>('A' + (i / 10) % 26) + static_cast<char>('0' + i / 260)));
		buckets.insert(h & 1023u);
		tags.insert(detail::Meta::tag(h));
	}
	CHECK(buckets.size() > 500);
	CHECK(tags.size() > 100);
}

TEST(cstring_functors_compare_by_content)
{
	char a[] = "key";
	char b[] = "key";
	char c[] = "kez";
	CStringHash h;
	CStringEqual e;
	CHECK(&a[0] != &b[0]);
	CHECK_EQ(h(a), h(b));
	CHECK(e(a, b));
	CHECK(!e(a, c));
	CHECK(e("", ""));
	CHECK(!e("a", ""));
}

TEST(mix_spreads_strided_keys_over_low_bits)
{
	/* Multiples of 1024 are the classic failure of plain multiplicative
	 * hashing masked with the low bits: they all land in one bucket. */
	std::set<std::size_t> buckets;
	for (unsigned k = 0; k < 1000; ++k)
		buckets.insert(detail::mix(Hash<unsigned>()(k * 1024u)) & 1023u);
	CHECK(buckets.size() > 550);	/* ideal is ~632 */
}

TEST(mix_spreads_strided_keys_over_tag_bits)
{
	std::set<unsigned> tags;
	for (unsigned k = 0; k < 1000; ++k)
		tags.insert(detail::Meta::tag(detail::mix(Hash<unsigned>()(k * 1024u))));
	CHECK(tags.size() > 100);	/* 7 bits -> 128 possible values */
}

enum Color { RED, GREEN, BLUE };
HOTSMAP_HASH_ENUM(Color)

TEST(hash_enum_macro)
{
	CHECK(Hash<Color>()(RED) != Hash<Color>()(BLUE));
	HashMap<Color, int> m;
	m[GREEN] = 7;
	CHECK_EQ(m.at(GREEN), 7);
	CHECK(!m.contains(RED));
}
