// SPDX-License-Identifier: Apache-2.0

// Match the MV_DEBUG_* bits in src/include/malvado/malvado.h.
pub(crate) const FPS: u32 = 1;
pub(crate) const STATS: u32 = 2;
pub(crate) const COLLIDERS: u32 = 4;
pub(crate) const WORLD: u32 = 8;
pub(crate) const BOUNDS: u32 = 16;
pub(crate) const PIVOTS: u32 = 32;
pub(crate) const PROCESS_IDS: u32 = 64;

pub(crate) const DEBUG_LAYERS: &[(&str, u32)] = &[
    ("fps", FPS),
    ("stats", STATS),
    ("colliders", COLLIDERS),
    ("world", WORLD),
    ("bounds", BOUNDS),
    ("pivots", PIVOTS),
    ("process_ids", PROCESS_IDS),
];

pub(crate) const LOG_LEVELS: [&str; 6] = ["trace", "debug", "info", "warn", "error", "off"];
