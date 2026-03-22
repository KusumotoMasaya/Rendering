#include "core/utility/Sort.h"

void Sort::Radix::LSD(std::vector<UINT64>& v)
{
	const size_t n = v.size();
	if (n <= 1) {
		return;
	}

	std::vector<UINT64> buffer(n);

	constexpr size_t BUCKETS = 256;

	std::array<size_t, BUCKETS> count{};

	for (int pass = 0; pass < 8; ++pass) {
		count.fill(0);

		for (size_t i = 0; i < n; ++i) {
			uint8_t key = static_cast<uint8_t>((v[i] >> (pass * 8)) & 0xFFu);
			++count[key];
		}

		for (size_t i = 1; i < BUCKETS; ++i) {
			count[i] += count[i - 1];
		}

		for (size_t i = n; i > 0; --i) {
			uint64_t val = v[i - 1];
			uint8_t key = static_cast<uint8_t>((val >> (pass * 8)) & 0xFFu);
			size_t pos = --count[key];
			buffer[pos] = val;
		}

		v.swap(buffer);
	}

}


