#include "filament_change_phases.hpp"

#include <option/has_mmu2.h>

namespace ClientResponses {

// declare 2d arrays of single buttons for radio buttons
constinit const EnumArray<PhasesLoadUnload, PhaseResponses, CountPhases<PhasesLoadUnload>()> LoadUnloadResponses {
    { PhasesLoadUnload::initial, {} },
        { PhasesLoadUnload::ChangingTool, {} },
        { PhasesLoadUnload::Parking_stoppable, { Response::Stop } },
        { PhasesLoadUnload::Parking_unstoppable, {} },
        { PhasesLoadUnload::WaitingTemp_stoppable, { Response::Stop } },
        { PhasesLoadUnload::WaitingTemp_unstoppable, {} },
        { PhasesLoadUnload::Ramming_stoppable, { Response::Stop } },
        { PhasesLoadUnload::Ramming_unstoppable, {} },
        { PhasesLoadUnload::Unloading_stoppable, { Response::Stop } },
        { PhasesLoadUnload::Unloading_unstoppable, {} },
        { PhasesLoadUnload::IsFilamentUnloaded, { Response::Yes, Response::No } },
        { PhasesLoadUnload::FilamentNotInFS, { Response::Help } },
        { PhasesLoadUnload::ManualUnload_continuable, { Response::Continue, Response::Retry } },
        { PhasesLoadUnload::ManualUnload_uncontinuable, { Response::Help, Response::Retry } },
        { PhasesLoadUnload::UserPush_stoppable, { Response::Continue, Response::Stop } },
        { PhasesLoadUnload::UserPush_unstoppable, { Response::Continue } },
        { PhasesLoadUnload::MakeSureInserted_stoppable, { Response::Stop, Response::Help } },
        { PhasesLoadUnload::MakeSureInserted_unstoppable, { Response::Help } },
        { PhasesLoadUnload::Inserting_stoppable, { Response::Stop } },
        { PhasesLoadUnload::Inserting_unstoppable, {} },
        { PhasesLoadUnload::IsFilamentInGear, { Response::Yes, Response::No } },
        { PhasesLoadUnload::Ejecting_stoppable, { Response::Stop } },
        { PhasesLoadUnload::Ejecting_unstoppable, {} },
#if HAS_SIDE_FSENSOR() && HAS_EXTRUDER_FSENSOR()
        { PhasesLoadUnload::LoadingObstruction_stoppable, { Response::Retry, Response::Stop } },
        { PhasesLoadUnload::LoadingObstruction_unstoppable, { Response::Retry, Response::Help } },
#endif
        { PhasesLoadUnload::Loading_stoppable, { Response::Stop } },
        { PhasesLoadUnload::Loading_unstoppable, {} },
        { PhasesLoadUnload::LoadingToGears_stoppable, { Response::Stop } },
        { PhasesLoadUnload::LoadingToGears_unstoppable, {} },
        { PhasesLoadUnload::Purging_stoppable, { Response::Stop } },
        { PhasesLoadUnload::Purging_unstoppable, {} },
        { PhasesLoadUnload::AwaitingFilament_stoppable, { Response::Stop } },
        { PhasesLoadUnload::AwaitingFilament_unstoppable, {} },
        { PhasesLoadUnload::IsColor, { Response::Yes, Response::Purge_more, Response::Retry } },
        { PhasesLoadUnload::IsColorPurge, { Response::Yes, Response::Purge_more } },
        { PhasesLoadUnload::Unparking, {} },
#if HAS_NOZZLE_CLEANER()
        { PhasesLoadUnload::UnloadNozzleCleaning, {} },
        { PhasesLoadUnload::LoadNozzleCleaning, {} },
#endif
#if HAS_LOADCELL() && HAS_EXTRUDER_FSENSOR()
        { PhasesLoadUnload::FilamentStuck, { Response::Unload, Response::Ignore, Response::Disable } },
#endif
#if HAS_AUTO_RETRACT()
        { PhasesLoadUnload::AutoRetracting, {} },
#endif
#if HAS_ANFC()
        { PhasesLoadUnload::OPT_UncommitedUsage, { Response::Ignore } },
#endif

#if HAS_INDX()
        { PhasesLoadUnload::FilamentCalibrationFailed, { Response::Retry, Response::Unload } },
#endif
#if HAS_MMU2()
        { PhasesLoadUnload::LoadFilamentIntoMMU, { Response::Continue } },
        { PhasesLoadUnload::MMUDummyStartNoAttention, {} },

        { PhasesLoadUnload::MMU_EngagingIdler, { Response::Abort } },
        { PhasesLoadUnload::MMU_DisengagingIdler, { Response::Abort } },
        { PhasesLoadUnload::MMU_UnloadingToFinda, { Response::Abort } },
        { PhasesLoadUnload::MMU_UnloadingToPulley, { Response::Abort } },
        { PhasesLoadUnload::MMU_FeedingToFinda, { Response::Abort } },
        { PhasesLoadUnload::MMU_FeedingToBondtech, { Response::Abort } },
        { PhasesLoadUnload::MMU_FeedingToNozzle, { Response::Abort } },
        { PhasesLoadUnload::MMU_AvoidingGrind, { Response::Abort } },
        { PhasesLoadUnload::MMU_FinishingMoves, { Response::Abort } },
        { PhasesLoadUnload::MMU_ERRDisengagingIdler, { Response::Abort } },
        { PhasesLoadUnload::MMU_ERREngagingIdler, { Response::Abort } },
        { PhasesLoadUnload::MMU_ERRWaitingForUser, { Response::Retry, Response::Abort, Response::Continue, Response::Restart, Response::Unload, Response::Stop, Response::MMU_disable } },
        { PhasesLoadUnload::MMU_ERRInternal, { Response::Abort } },
        { PhasesLoadUnload::MMU_ERRHelpingFilament, { Response::Abort } },
        { PhasesLoadUnload::MMU_ERRTMCFailed, { Response::Abort } },
        { PhasesLoadUnload::MMU_UnloadingFilament, { Response::Abort } },
        { PhasesLoadUnload::MMU_LoadingFilament, { Response::Abort } },
        { PhasesLoadUnload::MMU_SelectingFilamentSlot, { Response::Abort } },
        { PhasesLoadUnload::MMU_PreparingBlade, { Response::Abort } },
        { PhasesLoadUnload::MMU_PushingFilament, { Response::Abort } },
        { PhasesLoadUnload::MMU_PerformingCut, { Response::Abort } },
        { PhasesLoadUnload::MMU_ReturningSelector, { Response::Abort } },
        { PhasesLoadUnload::MMU_ParkingSelector, { Response::Abort } },
        { PhasesLoadUnload::MMU_EjectingFilament, { Response::Abort } },
        { PhasesLoadUnload::MMU_RetractingFromFinda, { Response::Abort } },
        { PhasesLoadUnload::MMU_Homing, { Response::Abort } },
        { PhasesLoadUnload::MMU_MovingSelector, { Response::Abort } },
        { PhasesLoadUnload::MMU_FeedingToFSensor, { Response::Abort } },
        { PhasesLoadUnload::MMU_HWTestBegin, { Response::Abort } },
        { PhasesLoadUnload::MMU_HWTestIdler, { Response::Abort } },
        { PhasesLoadUnload::MMU_HWTestSelector, { Response::Abort } },
        { PhasesLoadUnload::MMU_HWTestPulley, { Response::Abort } },
        { PhasesLoadUnload::MMU_HWTestCleanup, { Response::Abort } },
        { PhasesLoadUnload::MMU_HWTestExec, { Response::Abort } },
        { PhasesLoadUnload::MMU_HWTestDisplay, { Response::Abort } },
        { PhasesLoadUnload::MMU_ErrHwTestFailed, { Response::Abort } },
#endif
};

} // namespace ClientResponses
