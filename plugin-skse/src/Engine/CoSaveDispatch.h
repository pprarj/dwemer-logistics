// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure record-type matching for the shared forward-only co-save load loop.

#pragma once

#include <cstdint>
#include <functional>
#include <vector>

namespace DwemerLogistics::Engine
{
	struct CoSaveRecordHandler
	{
		std::uint32_t type = 0;
		// Called once per record of `type`, with the cursor positioned on it.
		std::function<void(std::uint32_t a_version, std::uint32_t a_length)> handle;
	};

	struct CoSaveUnknownRecord
	{
		std::uint32_t type = 0;
		std::uint32_t length = 0;
	};

	struct CoSaveDispatchResult
	{
		std::vector<CoSaveUnknownRecord> unknown;  // records no handler claimed
		std::size_t handled = 0;
	};

	// a_next: bool(std::uint32_t& type, std::uint32_t& version, std::uint32_t& length),
	// the shape of SerializationInterface::GetNextRecordInfo.
	template <class NextFn>
	CoSaveDispatchResult DispatchCoSaveRecords(NextFn&& a_next, const std::vector<CoSaveRecordHandler>& a_handlers)
	{
		CoSaveDispatchResult result;
		std::uint32_t type = 0;
		std::uint32_t version = 0;
		std::uint32_t length = 0;
		while (a_next(type, version, length)) {
			const CoSaveRecordHandler* match = nullptr;
			for (const auto& handler : a_handlers) {
				if (handler.type == type) {
					match = &handler;
					break;
				}
			}
			if (match && match->handle) {
				match->handle(version, length);
				++result.handled;
			} else {
				result.unknown.push_back({ type, length });
			}
		}
		return result;
	}
}
