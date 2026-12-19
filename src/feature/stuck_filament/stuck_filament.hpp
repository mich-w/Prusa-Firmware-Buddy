/// @file
#pragma once

#include <cstdint>
#include <optional>

/// Print-level handling of the extruder jolts seen by the stuck filament detector:
/// per-print statistics and the optional automatic slowdown.
namespace stuck_filament {

/// After a slowdown, further jolts are left to take effect on the newly planned moves before the next step
inline constexpr uint32_t SLOWDOWN_COOLDOWN_MS = 5000;

struct Stats {
    uint32_t jolts = 0;
    uint32_t stalls = 0;
    uint32_t slowdowns = 0;
    /// Raw filter units, comparable with the detection threshold
    float peak = 0;
    /// Raw filter units, response of the opposite sign that the detection ignores
    float reverse_peak = 0;
};

/// Applies the stored detection threshold to the detector.
void load_threshold();

/// Applies the stored automatic slowdown settings: on/off, step and limit.
/// A stall with the print speed at the limit pauses the print.
void load_auto_slowdown();

/// Starts counting the jolts of a new print, or of one resumed after a power panic (its earlier jolts are lost).
void print_started();

/// Stores the statistics of the print that just ended and resets the print speed if the automatic slowdown lowered it.
/// Calls without a print in between do nothing.
void print_finished();

/// Marlin task, after each evaluation of the detector.
/// Lowers the print speed on new jolts if the automatic slowdown is enabled.
/// @param stall_reported the detector asks to pause the print for stuck filament
/// @returns whether to pause the print for stuck filament
bool handle_jolts(bool stall_reported);

/// Statistics of the running print, or of the last one when not printing.
Stats print_stats();

/// Statistics of all prints including the running one; peaks are not tracked.
Stats total_stats();

/// How long ago the running print saw its latest jolt.
/// Empty when not printing, when the print has had no jolt yet or when the warning was cleared since.
/// Drives the jolt warnings: the header icon, the print screen item and the status lights.
std::optional<uint32_t> ms_since_last_jolt();

/// Clears the jolt warnings of the running print until its next jolt. The statistics are kept.
void clear_jolt_warning();

} // namespace stuck_filament
