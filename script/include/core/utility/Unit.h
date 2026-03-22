#pragma once

constexpr unsigned long long operator"" _KB(unsigned long long x) {
	return x * 1024;
}

constexpr unsigned long long operator"" _MB(unsigned long long x) {
	return x * 1024 * 1024;
}

constexpr unsigned long long operator"" _GB(unsigned long long x) {
	return x * 1024 * 1024 * 1024;
}