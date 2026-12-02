// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for TestFramework.

#pragma once

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace DwemerLogistics::Tests
{
	using TestFn = void (*)();

	struct TestCase
	{
		std::string name;
		TestFn fn;
	};

	inline std::vector<TestCase>& Registry()
	{
		static std::vector<TestCase> registry;
		return registry;
	}

	inline int& FailureCount()
	{
		static int failures = 0;
		return failures;
	}

	struct Registrar
	{
		Registrar(const char* name, TestFn fn) { Registry().push_back({ name, fn }); }
	};
}

#define DL_TEST(name)                                                                     \
	static void name();                                                                    \
	static ::DwemerLogistics::Tests::Registrar registrar_##name(#name, &name);             \
	static void name()

#define DL_CHECK(cond)                                                                    \
	do {                                                                                    \
		if (!(cond)) {                                                                     \
			std::cerr << "  FAIL: " << #cond << " (" << __FILE__ << ":" << __LINE__ << ")\n"; \
			++::DwemerLogistics::Tests::FailureCount();                                    \
		}                                                                                   \
	} while (0)

#define DL_CHECK_EQ(a, b)                                                                  \
	do {                                                                                    \
		auto dl_a = (a);                                                                   \
		auto dl_b = (b);                                                                   \
		if (!(dl_a == dl_b)) {                                                             \
			std::cerr << "  FAIL: " << #a << " == " << #b << " (got " << dl_a              \
			          << ", expected " << dl_b << ") (" << __FILE__ << ":" << __LINE__ << ")\n"; \
			++::DwemerLogistics::Tests::FailureCount();                                    \
		}                                                                                   \
	} while (0)

#define DL_CHECK_NEAR(a, b, eps)                                                           \
	do {                                                                                    \
		auto dl_a = (a);                                                                   \
		auto dl_b = (b);                                                                   \
		if (std::fabs(static_cast<double>(dl_a) - static_cast<double>(dl_b)) > (eps)) {    \
			std::cerr << "  FAIL: " << #a << " ~= " << #b << " (got " << dl_a              \
			          << ", expected " << dl_b << ") (" << __FILE__ << ":" << __LINE__ << ")\n"; \
			++::DwemerLogistics::Tests::FailureCount();                                    \
		}                                                                                   \
	} while (0)
