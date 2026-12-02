// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for config.

#include "TestFramework.h"

#include "Engine/Config.h"

using namespace DwemerLogistics::Engine;

DL_TEST(Config_DefaultValuesAreAlreadyInRange)
{
	Config config;
	DL_CHECK(ClampToSafeRanges(config));
	DL_CHECK_NEAR(config.craftingQueue.secondsPerUnit, 0.35, 1e-9);
}

DL_TEST(Config_ZeroOrNegativeSecondsPerUnitIsClampedToPositiveFloor)
{
	Config config;
	config.craftingQueue.secondsPerUnit = 0.0;
	DL_CHECK(!ClampToSafeRanges(config));
	DL_CHECK(config.craftingQueue.secondsPerUnit > 0.0);

	Config negative;
	negative.craftingQueue.secondsPerUnit = -5.0;
	DL_CHECK(!ClampToSafeRanges(negative));
	DL_CHECK(negative.craftingQueue.secondsPerUnit > 0.0);
}

DL_TEST(Config_NegativeDepositRadiusIsClampedToZero)
{
	Config config;
	config.containerRouting.depositRadius = -100.0f;
	DL_CHECK(!ClampToSafeRanges(config));
	DL_CHECK_NEAR(config.containerRouting.depositRadius, 0.0f, 1e-6f);
}

DL_TEST(Config_NegativeStationRadiusIsClampedToZero)
{
	Config config;
	config.craftingQueue.stationRadius = -50.0f;
	DL_CHECK(!ClampToSafeRanges(config));
	DL_CHECK_NEAR(config.craftingQueue.stationRadius, 0.0f, 1e-6f);
}

DL_TEST(Config_ZeroMaxItemsPerOperationIsClampedToAtLeastOne)
{
	Config config;
	config.safety.maxItemsPerOperation = 0;
	DL_CHECK(!ClampToSafeRanges(config));
	DL_CHECK(config.safety.maxItemsPerOperation >= 1);
}

DL_TEST(Config_UnrecognizedLogLevelFallsBackToInfo)
{
	Config config;
	config.logLevel = "verbose";
	DL_CHECK(!ClampToSafeRanges(config));
	DL_CHECK(config.logLevel == "info");
}

DL_TEST(Config_UnrecognizedModifierBitsAreMaskedOff)
{
	Config config;
	config.craftingQueue.hotkeyOpenPanelModifiers = 0xFFu;  // bits beyond Shift|Ctrl|Alt
	DL_CHECK(!ClampToSafeRanges(config));
	DL_CHECK(config.craftingQueue.hotkeyOpenPanelModifiers == HotkeyModifier::kAll);
}

DL_TEST(Config_RecognizedModifierBitsAreLeftUnchanged)
{
	Config config;
	config.containerRouting.hotkeyDepositModifiers = HotkeyModifier::kCtrl | HotkeyModifier::kShift;
	DL_CHECK(ClampToSafeRanges(config));
	DL_CHECK(config.containerRouting.hotkeyDepositModifiers == (HotkeyModifier::kCtrl | HotkeyModifier::kShift));
}

DL_TEST(Config_RecognizedLogLevelsAreLeftUnchanged)
{
	Config traceConfig;
	traceConfig.logLevel = "trace";
	DL_CHECK(ClampToSafeRanges(traceConfig));
	DL_CHECK(traceConfig.logLevel == "trace");

	Config debugConfig;
	debugConfig.logLevel = "debug";
	DL_CHECK(ClampToSafeRanges(debugConfig));
	DL_CHECK(debugConfig.logLevel == "debug");
}
