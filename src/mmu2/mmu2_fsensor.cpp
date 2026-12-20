#include <feature/filament_sensor/filament_sensors_handler.hpp>
#include "../../lib/Marlin/Marlin/src/feature/prusa/MMU2/mmu2_fsensor.h"

namespace MMU2 {

FilamentState WhereIsFilament() {
    return FSensors_instance().WhereIsFilament();
}

void RefreshFSensorsEnabled() {
    FSensors_instance().request_enable_state_update();
}

FSensorBlockRunout::FSensorBlockRunout() {
    FSensors_instance().IncEvLock();
}

FSensorBlockRunout::~FSensorBlockRunout() {
    FSensors_instance().DecEvLock();
}

} // namespace MMU2
