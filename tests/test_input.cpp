// SPDX-License-Identifier: MIT
#include "test.h"

#include "ngpc/input_script.h"
#include "ngpc/machine.h"

TEST_SUITE(input)
{
	ngpc::InputScript s;
	std::string err;
	CHECK(s.parse("# title\n0 -\n100 A\n110 -\n200 up+B # both\n", &err));
	CHECK_EQ(s.buttons_at(0), 0);
	CHECK_EQ(s.buttons_at(99), 0);
	CHECK_EQ(s.buttons_at(100), ngpc::PAD_A);
	CHECK_EQ(s.buttons_at(109), ngpc::PAD_A);
	CHECK_EQ(s.buttons_at(110), 0);
	CHECK_EQ(s.buttons_at(5000), ngpc::PAD_UP | ngpc::PAD_B);
	ngpc::InputScript bad;
	CHECK(!bad.parse("10 Z\n", &err));
}
