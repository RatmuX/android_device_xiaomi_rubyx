/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include <unwindstack/Elf.h>
#include <unwindstack/MapInfo.h>

#include <cstdint>

// android-17.0.0_r2 made unwindstack::Elf::GetRelPc() const, which changed its mangled name.
extern "C" uint64_t _ZN11unwindstack3Elf8GetRelPcEmPNS_7MapInfoE(const unwindstack::Elf* thisptr,
                                                                 uint64_t pc,
                                                                 unwindstack::MapInfo* mapInfo) {
    return thisptr->GetRelPc(pc, mapInfo);
}
