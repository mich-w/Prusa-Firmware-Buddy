/// @file
#include "PrusaGcodeSuite.hpp"
#include <algorithm>
#include <optional>
#include <feature/prusa/e-stall_detector.h>
#include <Marlin/src/module/planner.h>
#include <option/has_loadcell.h>
#if HAS_LOADCELL()
    #include <feature/stuck_filament/stuck_filament.hpp>
#endif
#include <config_store/store_instance.hpp>
#include <logging/log.hpp>

LOG_COMPONENT_REF(MarlinServer);

namespace {
enum class IsPermanent { no,
    yes };
enum class Restore { no,
    yes };

#if HAS_LOADCELL()
void m591_no_parser(std::optional<bool> opt_enable_e_stall, std::optional<uint16_t> opt_threshold_k, IsPermanent is_permanent, Restore restore, std::optional<std::tuple<uint32_t, uint32_t>> ignore) {
    // wait for all previously queued moves to finish to only apply the new settings for moves that follow
    planner.synchronize();

    if (restore == Restore::yes) {
        bool enabled_in_eeprom = config_store().stuck_filament_detection.get();
        EMotorStallDetector::Instance().SetEnabled(enabled_in_eeprom);
        stuck_filament::load_threshold();
        log_info(MarlinServer, "E-stall detection %s (restore)", enabled_in_eeprom ? "on" : "off");
        return; // ignore remaining parameters
    }

    if (opt_enable_e_stall) {
        bool enable_e_stall = *opt_enable_e_stall;

        // write to eeprom
        if (is_permanent == IsPermanent::yes) {
            config_store().stuck_filament_detection.set(enable_e_stall);
        }

        EMotorStallDetector::Instance().SetEnabled(enable_e_stall);
        log_info(MarlinServer, "E-stall detection %s%s", enable_e_stall ? "on" : "off", is_permanent == IsPermanent::yes ? " permanent" : "");
    }

    if (opt_threshold_k) {
        if (is_permanent == IsPermanent::yes) {
            config_store().stuck_filament_threshold_k.set(*opt_threshold_k);
        }
        EMotorStallDetector::Instance().SetDetectionThreshold(*opt_threshold_k * 1000.f);
        log_info(MarlinServer, "E-stall threshold %u k%s", static_cast<unsigned>(*opt_threshold_k), is_permanent == IsPermanent::yes ? " permanent" : "");
    }

    if (!opt_enable_e_stall && !opt_threshold_k) {
        SERIAL_ECHOLNPAIR_F("Filament stuck detection ", EMotorStallDetector::Instance().Enabled() ? "on" : "off");
        SERIAL_ECHOLNPAIR_F("Filament stuck threshold ", EMotorStallDetector::Instance().DetectionThreshold() / 1000.f);
    }

    if (ignore.has_value()) {
        auto [count, forget] = ignore.value();
        EMotorStallDetector::Instance().SetIgnore(count, forget);
    }
}
#endif // HAS_LOADCELL()
} // anonymous namespace

/** \addtogroup G-Codes
 * @{
 */

/**### M591: Enable/Disable Filament stuck monitoring <a href="https://reprap.org/wiki/G-code#M591:_Configure_filament_monitoring">M591: Configure filament monitoring</a>
 *
 * Only MK3.9/S, MK4/S, iX and XL
 *
 *#### Usage
 *
 *    M591 [ S | T | P | R ]
 *
 *#### Parameters
 *
 * - `S` - Enable / Disable
 * - `T` - detection threshold, in thousands of the raw filter response (default 500)
 * - `P` - change of `S` and `T` is permanent
 * - `R` - restore the enabled state and the threshold, this parameter has priority over `S`, `T` and `P` and discards them
 * - `I` - ignore this many skips before reporting (0 = report immediatelly, 1 - report the second if within the forget time)
 * - `F` - forget a skip after this time (in combination with I, in ms)
 *   Set both at once.
 *
 *   TODO: Can one parameter take two numbers?
 *
 * Without `S` and `T` prints the current state of Filament stuck monitoring (on/off) and the threshold
 */

void PrusaGcodeSuite::M591() {
#if HAS_LOADCELL()
    std::optional<bool> enable_e_stall;
    if (parser.seen('S')) {
        enable_e_stall = parser.byteval('S') == 1;
    }
    std::optional<uint16_t> threshold_k;
    if (parser.seen('T')) {
        threshold_k = static_cast<uint16_t>(std::clamp<int32_t>(parser.value_long(), 1, 10'000));
    }
    IsPermanent is_permanent = parser.seen('P') ? IsPermanent::yes : IsPermanent::no;
    Restore restore = parser.seen('R') ? Restore::yes : Restore::no;
    std::optional<std::tuple<uint32_t, uint32_t>> ignore = std::nullopt;
    if (parser.seen('I') && parser.seen('F')) {
        ignore = std::make_tuple(parser.ulongval('I'), parser.ulongval('F'));
    }
    m591_no_parser(enable_e_stall, threshold_k, is_permanent, restore, ignore);
#else
    SERIAL_ECHOLN("Filament stuck detection not supported");
#endif // HAS_LOADCELL()
}

/** @}*/
