// SPDX-License-Identifier: MIT
#include "test.h"

int main(int argc, char **argv)
{
	auto &s = t::suites();
	if (argc > 1) {
		auto it = s.find(argv[1]);
		if (it == s.end()) {
			std::fprintf(stderr, "no suite %s\n", argv[1]);
			return 1;
		}
		it->second();
	} else {
		for (auto &[name, fn] : s)
			fn();
	}
	if (t::failures())
		std::fprintf(stderr, "%d check(s) failed\n", t::failures());
	return t::failures() ? 1 : 0;
}
