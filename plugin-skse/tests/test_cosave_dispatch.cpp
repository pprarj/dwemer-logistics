// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for cosave dispatch.

#include "TestFramework.h"

#include "Engine/CoSaveDispatch.h"
#include "Engine/NameFilter.h"

using namespace DwemerLogistics::Engine;

namespace
{
	struct FakeRecord
	{
		std::uint32_t type;
		std::uint32_t version;
		std::uint32_t length;
	};

	// One forward-only cursor, like SerializationInterface::GetNextRecordInfo.
	struct FakeCursor
	{
		std::vector<FakeRecord> records;
		std::size_t pos = 0;
		bool operator()(std::uint32_t& t, std::uint32_t& v, std::uint32_t& l)
		{
			if (pos >= records.size()) {
				return false;
			}
			t = records[pos].type;
			v = records[pos].version;
			l = records[pos].length;
			++pos;
			return true;
		}
	};

	constexpr std::uint32_t kDLCR = 0x444c4352;
	constexpr std::uint32_t kDLAS = 0x444c4153;
}

DL_TEST(CoSaveDispatch_EachRecordGoesToItsOwnHandler)
{
	// The defect: DLCR first, DLAS second. Both handlers must run.
	FakeCursor cursor{ { { kDLCR, 3, 100 }, { kDLAS, 1, 4 } } };
	int registry = 0;
	int stash = 0;
	std::uint32_t stashVersion = 0;
	const auto result = DispatchCoSaveRecords(cursor,
		{ { kDLCR, [&](std::uint32_t, std::uint32_t) { ++registry; } },
			{ kDLAS, [&](std::uint32_t v, std::uint32_t) { ++stash; stashVersion = v; } } });
	DL_CHECK_EQ(registry, 1);
	DL_CHECK_EQ(stash, 1);
	DL_CHECK_EQ(stashVersion, static_cast<std::uint32_t>(1));
	DL_CHECK_EQ(result.handled, static_cast<std::size_t>(2));
	DL_CHECK(result.unknown.empty());
}

DL_TEST(CoSaveDispatch_OrderOfRecordsDoesNotMatter)
{
	FakeCursor cursor{ { { kDLAS, 1, 4 }, { kDLCR, 3, 100 } } };
	int registry = 0;
	int stash = 0;
	DispatchCoSaveRecords(cursor,
		{ { kDLCR, [&](std::uint32_t, std::uint32_t) { ++registry; } },
			{ kDLAS, [&](std::uint32_t, std::uint32_t) { ++stash; } } });
	DL_CHECK_EQ(registry, 1);
	DL_CHECK_EQ(stash, 1);
}

DL_TEST(CoSaveDispatch_UnknownRecordIsReportedNotConsumedByAHandler)
{
	FakeCursor cursor{ { { 0x58585858, 1, 9 }, { kDLAS, 1, 4 } } };
	int stash = 0;
	const auto result =
		DispatchCoSaveRecords(cursor, { { kDLAS, [&](std::uint32_t, std::uint32_t) { ++stash; } } });
	DL_CHECK_EQ(stash, 1);
	DL_CHECK_EQ(result.unknown.size(), static_cast<std::size_t>(1));
	DL_CHECK_EQ(result.unknown[0].type, static_cast<std::uint32_t>(0x58585858));
	DL_CHECK_EQ(result.unknown[0].length, static_cast<std::uint32_t>(9));
}

DL_TEST(CoSaveDispatch_NoRecordMeansNoHandlerCall)
{
	FakeCursor cursor{ {} };
	int calls = 0;
	const auto result =
		DispatchCoSaveRecords(cursor, { { kDLAS, [&](std::uint32_t, std::uint32_t) { ++calls; } } });
	DL_CHECK_EQ(calls, 0);
	DL_CHECK_EQ(result.handled, static_cast<std::size_t>(0));
}

DL_TEST(NameFilter_EmptyNeedleMatchesEverything)
{
	DL_CHECK(NameMatchesFilter("Blue Mountain Flower", ""));
	DL_CHECK(NameMatchesFilter("", ""));
}

DL_TEST(NameFilter_CaseInsensitiveSubstring)
{
	DL_CHECK(NameMatchesFilter("Blue Mountain Flower", "mountain"));
	DL_CHECK(NameMatchesFilter("Blue Mountain Flower", "FLOWER"));
	DL_CHECK(NameMatchesFilter("Blue Mountain Flower", "e Mou"));
}

DL_TEST(NameFilter_NoMatchAndNeedleLongerThanName)
{
	DL_CHECK(!NameMatchesFilter("Salt Pile", "mountain"));
	DL_CHECK(!NameMatchesFilter("Salt", "Salt Pile"));
}
