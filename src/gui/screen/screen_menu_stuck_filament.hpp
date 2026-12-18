/// @file
#pragma once

#include <basic_screen_menu.hpp>

#include <MItem_tools.hpp>
#include <MItem_menus.hpp>

using ScreenMenuStuckFilament_ = BasicScreenMenu<
    MI_STUCK_FILAMENT_DETECTION,
    MI_STUCK_FILAMENT_THRESHOLD,
    MI_JOLT_AUTO_SLOWDOWN,
    MI_JOLT_SLOWDOWN_STEP,
    MI_JOLT_SLOWDOWN_LIMIT>;

class ScreenMenuStuckFilament final : public ScreenMenuStuckFilament_ {
public:
    ScreenMenuStuckFilament()
        : ScreenMenuStuckFilament_ {
            _("STUCK FILAMENT"),
            &img::settings_16x16,
        } {}
};
