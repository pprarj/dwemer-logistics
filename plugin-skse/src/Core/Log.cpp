// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Rotating SKSE log; retain three previous launches and apply the configured level.

#include "Log.h"

#include "Version.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <filesystem>
#include <format>
#include <string>

namespace DwemerLogistics::Core::Log
{
	namespace
	{
		// How many previous sessions survive. Three, the
		// same depth as the game's own Papyrus.N.log.
		constexpr int kKeptLogs = 3;

		// Rotates BY SESSION, not by size: DwemerLogistics.log is always the
		// current run,.1.log the previous run, up to.3.log. Before this the
		// sink truncated the file on every launch, so a measurement session
		// was lost as soon as the game was started again.
		//
		// Mechanism copied from the rotation helper's RotateLogs.
		// Every filesystem call takes the error_code overload and nothing
		// throws: if a rename fails the sink still opens and truncates exactly
		// as before - a degraded log beats no log. Returns a description of
		// what went wrong (empty on success); it cannot log its own failure
		// because it runs before the logger exists.
		std::string RotateLogs(const std::filesystem::path& a_current)
		{
			std::error_code ec;

			const auto dir = a_current.parent_path();
			const auto stem = a_current.stem().string();
			const auto ext = a_current.extension().string();

			const auto nth = [&](int a_n) { return dir / std::format("{}.{}{}", stem, a_n, ext); };

			// The oldest falls off the end. Missing is not an error.
			std::filesystem::remove(nth(kKeptLogs), ec);

			// Shift down, oldest first so nothing is overwritten before it
			// has moved. A gap in the sequence is fine.
			for (int i = kKeptLogs - 1; i >= 1; --i) {
				std::filesystem::rename(nth(i), nth(i + 1), ec);
			}

			if (!std::filesystem::exists(a_current, ec)) {
				return {};
			}

			std::filesystem::rename(a_current, nth(1), ec);
			if (ec) {
				return std::format("the previous log could not be renamed ({}) - it was overwritten instead",
					ec.message());
			}
			return {};
		}
	}

	bool Init()
	{
		auto path = SKSE::log::log_directory();
		if (!path) {
			// No log directory - nothing to write to, and no way to report it.
			return false;
		}

		*path /= std::format("{}.log", Version::kProjectName);

		// Before the sink opens: the sink below truncates the file.
		const auto rotationProblem = RotateLogs(*path);

		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
		auto log = std::make_shared<spdlog::logger>("global log", std::move(sink));

		// Logging remains available after installation; initialize it once before SKSE::Init.
#ifndef NDEBUG
		log->set_level(spdlog::level::trace);
		log->flush_on(spdlog::level::trace);
#else
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
#endif

		spdlog::set_default_logger(std::move(log));
		spdlog::set_pattern("[%H:%M:%S.%e] [%l] %v");

		if (!rotationProblem.empty()) {
			spdlog::warn("Log: {}. The previous session's log is gone.", rotationProblem);
		}

		return true;
	}

	void ApplyConfiguredLevel(const std::string& a_level)
	{
#ifndef NDEBUG
		// Debug builds always stay at trace - see Init. Config cannot
		// downgrade the one build that most needs verbose logging.
		return;
#else
		auto level = spdlog::level::info;
		if (a_level == "trace") {
			level = spdlog::level::trace;
		} else if (a_level == "debug") {
			level = spdlog::level::debug;
		}

		if (auto logger = spdlog::default_logger()) {
			logger->set_level(level);
			logger->flush_on(level);
		}
#endif
	}
}
