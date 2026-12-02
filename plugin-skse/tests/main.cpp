// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for main.

#include "TestFramework.h"

int main()
{
	int total = 0;
	for (const auto& test : DwemerLogistics::Tests::Registry()) {
		std::cout << "[RUN]  " << test.name << "\n";
		test.fn();
		++total;
	}

	const int failures = DwemerLogistics::Tests::FailureCount();
	if (failures > 0) {
		std::cerr << total << " test case(s) run, " << failures << " assertion failure(s).\n";
		return 1;
	}

	std::cout << total << " test case(s) run, all assertions passed.\n";
	return 0;
}
