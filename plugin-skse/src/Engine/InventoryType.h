// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra
#pragma once
#include <string_view>

namespace DwemerLogistics::Engine
{
 // Inventory subset of CommonLib FormTypes.cpp. Old saves/presets use readable
 // names; live ItemRef values use native signatures. Do not rewrite saved text.
 inline std::string_view InventoryTypeSignature(std::string_view value)
 {
  struct Type { std::string_view name, signature; };
  constexpr Type types[] = {
   {"Armor", "ARMO"},
   {"Weapon", "WEAP"},
   {"Ammo", "AMMO"},
   {"Ingredient", "INGR"},
   {"AlchemyItem", "ALCH"},
   {"Book", "BOOK"},
   {"Misc", "MISC"},
   {"SoulGem", "SLGM"},
   {"KeyMaster", "KEYM"},
   {"Scroll", "SCRL"},
   {"Light", "LIGH"},
   {"Apparatus", "APPA"},
  };
  for (const auto& type : types) if (value == type.name || value == type.signature) return type.signature;
  return {};
 }
}
