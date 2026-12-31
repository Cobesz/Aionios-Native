// SPDX-License-Identifier: GPL-3.0-or-later
// Keys and pad buttons for what the shortcuts under ZL do: see xc3_shortcuts.cpp.
#pragma once
#include <cstdint>

#include "play_types.h"

namespace xc3::shortcuts {
struct Page {
    nxrt::play::Act act;
    uint32_t command;           // the hash the game names this page by, in the main game and in Future Redeemed
    uint32_t row = 0;           // the same page as a row of the main menu or of its System page
};
constexpr Page kPages[] = {
    {nxrt::play::Act::OpenCharacters, 0x0c6ccaa6, 0x33c4b403},
    {nxrt::play::Act::OpenHeroes, 0x82ce30b4, 0x1a144e7c},
    {nxrt::play::Act::OpenMap, 0xeb1d32c8, 0xbfe70800},
    {nxrt::play::Act::OpenAreaMap, 0x30a4f4d8},
    {nxrt::play::Act::OpenAffinityChart, 0x4984b186, 0xfb062ac8},
    {nxrt::play::Act::OpenQuests, 0xa15348ee, 0x1d287c63},
    {nxrt::play::Act::ShowQuestRoute, 0x4f78dfbe},
    {nxrt::play::Act::OpenItems, 0x91b22efe, 0x1a7d29d7},
    {nxrt::play::Act::OpenPartySkills, 0xa4e1d405, 0xb95df3a5},
    {nxrt::play::Act::OpenPartyFormation, 0x6b9c96ea},
    {nxrt::play::Act::OpenHeroRoster, 0xc1f11f6d, 0x384c68e0},
    {nxrt::play::Act::OpenTrainingDrills, 0xeb257142, 0x66f2e9bf},
    {nxrt::play::Act::OpenTips, 0xcbf6ae21, 0xfeea0d3f},
    {nxrt::play::Act::OpenControlGuide, 0x1f47080c, 0x78d9b92f},
    {nxrt::play::Act::OpenSystem, 0x7cea9974, 0x19d6f983},
    {nxrt::play::Act::OpenSave, 0x224f4f87, 0x01e143d6},
    {nxrt::play::Act::OpenChangeTime, 0x2b725118, 0x2c224263},
    {nxrt::play::Act::OpenOptions, 0xc1400c90, 0x234a56d1},
    {nxrt::play::Act::OpenAffinityGoals, 0x5b3aec56, 0x4b01a088},
    {nxrt::play::Act::OpenUnity, 0x23b88b9b, 0xb4b4bd64},
    {nxrt::play::Act::OpenCollectopaedia, 0x66790568},
    {nxrt::play::Act::OpenEnemypaedia, 0x888569c9},
    {nxrt::play::Act::OpenCommunity, 0xbf945ced, 0x56bb423f},
};

void install(uint64_t main_base);
bool presses_b();       // B is to be down now: an open menu is being closed (read by the input source at every poll)
}  // namespace xc3::shortcuts
