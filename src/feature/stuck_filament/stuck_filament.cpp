/// @file
#include "stuck_filament.hpp"

#include <algorithm>
#include <atomic>
#include <cinttypes>

#include <config_store/store_instance.hpp>
#include <feature/prusa/e-stall_detector.h>
#include <logging/log.hpp>
#include <module/motion.h>
#include <timing.h>

LOG_COMPONENT_REF(MarlinServer);

namespace stuck_filament {

static_assert(config_store_ns::defaults::stuck_filament_threshold_k * 1000.f == MotorStallFilter::default_detection_threshold);

namespace {

    std::atomic<bool> tracking = false;
    std::atomic<bool> auto_slowdown = false;
    std::atomic<int16_t> slowdown_step_percent = config_store_ns::defaults::jolt_slowdown_step_percent;
    std::atomic<int16_t> slowdown_limit_percent = config_store_ns::defaults::jolt_slowdown_limit_percent;
    std::atomic<uint32_t> slowdowns = 0;
    std::atomic<bool> jolt_seen = false;
    std::atomic<uint32_t> last_jolt_ms = 0;

    // Marlin task only
    uint32_t last_seen_jolts = 0;
    uint32_t last_slowdown_ms = 0;

    Stats current_print_stats() {
        const auto detector_stats = EMotorStallDetector::Instance().jolt_stats();
        return {
            .jolts = detector_stats.jolts,
            .stalls = detector_stats.stalls,
            .slowdowns = slowdowns.load(),
            .peak = detector_stats.peak,
            .reverse_peak = detector_stats.reverse_peak,
        };
    }

} // namespace

void load_threshold() {
    EMotorStallDetector::Instance().SetDetectionThreshold(config_store().stuck_filament_threshold_k.get() * 1000.f);
}

void load_auto_slowdown() {
    auto &store = config_store();
    slowdown_step_percent = store.jolt_slowdown_step_percent.get();
    slowdown_limit_percent = store.jolt_slowdown_limit_percent.get();
    auto_slowdown = store.stuck_filament_auto_slowdown.get();
}

void print_started() {
    auto &detector = EMotorStallDetector::Instance();
    detector.reset_jolt_stats();
    slowdowns = 0;
    jolt_seen = false;
    last_seen_jolts = 0;
    last_slowdown_ms = 0;
    load_auto_slowdown();
    tracking = true;
    detector.set_jolt_stats_active(true);
}

void print_finished() {
    if (!tracking) {
        return;
    }
    EMotorStallDetector::Instance().set_jolt_stats_active(false);
    const Stats stats = current_print_stats();
    tracking = false;
    if (stats.slowdowns > 0) {
        // Serial prints and moves outside prints start with the current speed
        feedrate_percentage = 100;
    }

    auto &store = config_store();
    auto transaction = store.get_backend().transaction_guard();
    store.extruder_jolts_last_print.set(stats.jolts);
    store.extruder_stalls_last_print.set(stats.stalls);
    store.jolt_slowdowns_last_print.set(stats.slowdowns);
    store.jolt_peak_last_print.set(stats.peak);
    store.jolt_reverse_peak_last_print.set(stats.reverse_peak);
    store.extruder_jolts_total.set(store.extruder_jolts_total.get() + stats.jolts);
    store.extruder_stalls_total.set(store.extruder_stalls_total.get() + stats.stalls);
    store.jolt_slowdowns_total.set(store.jolt_slowdowns_total.get() + stats.slowdowns);

    log_info(MarlinServer, "Print jolts %" PRIu32 ", stalls %" PRIu32 ", slowdowns %" PRIu32 ", peak %.0f, reverse peak %.0f",
        stats.jolts, stats.stalls, stats.slowdowns, static_cast<double>(stats.peak), static_cast<double>(stats.reverse_peak));
}

bool handle_jolts(bool stall_reported) {
    if (!tracking) {
        return stall_reported;
    }

    const uint32_t jolts = EMotorStallDetector::Instance().jolt_stats().jolts;
    const bool new_jolt = jolts != last_seen_jolts;
    last_seen_jolts = jolts;

    const uint32_t now_ms = ticks_ms();
    if (new_jolt) {
        last_jolt_ms = now_ms;
        jolt_seen = true;
    }

    if (!auto_slowdown) {
        return stall_reported;
    }

    bool cooling_down = slowdowns > 0 && ticks_diff(now_ms, last_slowdown_ms) < static_cast<int32_t>(SLOWDOWN_COOLDOWN_MS);

    const int16_t limit_percent = slowdown_limit_percent;
    if ((new_jolt || stall_reported) && !cooling_down && feedrate_percentage > limit_percent) {
        feedrate_percentage = std::max<int16_t>(static_cast<int16_t>(feedrate_percentage - slowdown_step_percent), limit_percent);
        last_slowdown_ms = now_ms;
        ++slowdowns;
        cooling_down = true;
        log_info(MarlinServer, "Extruder jolt: print speed lowered to %d %%", feedrate_percentage);
    }

    if (stall_reported && cooling_down) {
        // The moves planned before the slowdown are still running; give the lower speed a chance first
        EMotorStallDetector::Instance().ClearDetected();
        return false;
    }

    return stall_reported;
}

Stats print_stats() {
    if (tracking) {
        return current_print_stats();
    }
    auto &store = config_store();
    return {
        .jolts = store.extruder_jolts_last_print.get(),
        .stalls = store.extruder_stalls_last_print.get(),
        .slowdowns = store.jolt_slowdowns_last_print.get(),
        .peak = store.jolt_peak_last_print.get(),
        .reverse_peak = store.jolt_reverse_peak_last_print.get(),
    };
}

Stats total_stats() {
    auto &store = config_store();
    Stats stats {
        .jolts = store.extruder_jolts_total.get(),
        .stalls = store.extruder_stalls_total.get(),
        .slowdowns = store.jolt_slowdowns_total.get(),
    };
    if (tracking) {
        const Stats current = current_print_stats();
        stats.jolts += current.jolts;
        stats.stalls += current.stalls;
        stats.slowdowns += current.slowdowns;
    }
    return stats;
}

std::optional<uint32_t> ms_since_last_jolt() {
    if (!tracking || !jolt_seen) {
        return std::nullopt;
    }
    return static_cast<uint32_t>(ticks_diff(ticks_ms(), last_jolt_ms));
}

void clear_jolt_warning() {
    jolt_seen = false;
}

} // namespace stuck_filament
