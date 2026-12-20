#include <catch2/catch_test_macros.hpp>

#include <mmu2_mk4.h>
#include "mmu2_config_unittest.h"
#include <mmu2_config.h>
#include <algorithm>
#include <inttypes.h>
#include "mmu2_supported_version.h"
#include "stubs/stub_interfaces.h"

// @@TODO bugs:
// [ ] ReportErrorHook is being called 3x after the error occurs and even more often while the error is active
//     - ideally, the error hook shall be called only upon change
//     - but - MK3 abuses the error hooks for keeping the UI responsive
// [ ] Unload calls MakeSound before processing the request - do we want that?
// [x] Retry via a Button makes some strange call sequence:
//     - MMU button pushed (OK)
//     - Cooldown flag cleared (OK)
//     - Button (OK)
//     - Cooling timer stopped (OK)
//     - Saving and parking (WTF?) - it's because of a default buttonpressed handling - need an ugly hack to prevent this
//     - Heater cooldown pending (WTF?)
//     - Cooling timeout started (WTF?)
//
// TODO:
// [ ] heating in general - Check heating timeout - if the recovery heats up and proceeds correctly
// [ ] Autoretry procedure (should be the same like an ordinary button
// [ ] Command error
// [ ] Communication error + recovery

// workaround for unsupported constexpr constructors for basic_string and other STL containers in gcc < 12.x
#if __GNUC_PREREQ(12, 0)
// If  gcc_version >= 12.0
    #define constexpr_workaround constexpr
#else
    #define constexpr_workaround /* */
#endif

// if anything chokes here, all the unit tests need their MakeRegistersCommand and MakeRegistersQuery updated, otherwise the unit tests may cycle indefinitely
static_assert(MMU2::ProtocolLogic::regs8Count == 3);
static_assert(MMU2::ProtocolLogic::regs16Count == 3);
static_assert(MMU2::ProtocolLogic::initRegs8Count == 2);

void SimulateCommStart(MMU2::MMU2 &mmu) {
    mmu.Start();
    // functions that were mandatory to execute
    REQUIRE(mockLog.Matches({ "SetHotendTargetTemp(0)", "SetHotendCurrentTemp(0)", "MMU2Serial::begin", "power_on", "MMU2Serial::flush" }));

    // make sure the calls get into the "expected" sequence for later evaluation
    // it's a bit of a hack but these records must happen every time the MMU is starting
    mockLog.expected = mockLog.log;
    CHECK(mmu.State() == MMU2::xState::Connecting);

    // what appeared on the mmu-serial
    CHECK(mmu2SerialSim.TxBuffMatchesCRC("S0"));

    // mmu response on the mmu-serial
    mmu2SerialSim.SetRxBuffCRC("S0 A3");
    static_assert(MMU2::mmuVersionMajor == 3);
    mmu2SerialSim.txbuffQ.clear();
    mmu.mmu_loop();
    mmu2SerialSim.SetRxBuffCRC("S1 A0");
    static_assert(MMU2::mmuVersionMinor == 0);
    mmu2SerialSim.txbuffQ.clear();
    mmu.mmu_loop();
    mmu2SerialSim.SetRxBuffCRC("S2 A4");
    static_assert(MMU2::mmuVersionPatch == 4);
    mmu2SerialSim.txbuffQ.clear();
    mmu.mmu_loop();
    mmu2SerialSim.SetRxBuffCRC("S3 A912");
    mmu2SerialSim.txbuffQ.clear();
    mmu.mmu_loop();
    mmu2SerialSim.SetRxBuffCRC("Wb A");
    mmu2SerialSim.txbuffQ.clear();
    mmu.mmu_loop();
    mmu2SerialSim.SetRxBuffCRC("W14 A");
    mmu2SerialSim.txbuffQ.clear();
    mmu.mmu_loop();
    mmu2SerialSim.SetRxBuffCRC("f0 A");
    mmu2SerialSim.txbuffQ.clear();
    mmu.mmu_loop();
}

constexpr_workaround std::string ToHex(uint16_t c) {
    char tmp[16];
    snprintf(tmp, sizeof(tmp), "%x", c);
    return std::string(tmp);
}

constexpr_workaround std::string FormatReportProgressHook(char command, ProgressCode pc) {
    char tmp[32];
    snprintf(tmp, sizeof(tmp), "ReportProgressHook(%c, %" PRIu16 ")", command, (uint16_t)pc);
    return std::string(tmp);
}

constexpr_workaround std::string FormatReportErrorHook(char command, ErrorCode pc) {
    char tmp[32];
    snprintf(tmp, sizeof(tmp), "ReportErrorHook(%c, %" PRIu16 ")", command, (uint16_t)pc);
    return std::string(tmp);
}

constexpr_workaround std::string FormatBeginReport(char command) {
    char tmp[32];
    snprintf(tmp, sizeof(tmp), "BeginReport(%c, 1)", command);
    return std::string(tmp);
}

constexpr_workaround std::string FormatEndReport(char command) {
    char tmp[32];
    snprintf(tmp, sizeof(tmp), "EndReport(%c, 0)", command);
    return std::string(tmp);
}

constexpr_workaround IOSimRec MakeQueryResponseProgressM(const char *command, ProgressCode pc, std::vector<std::string> s, IOSimRec::WorkFunc w = nullptr) {
    return { "Q0", s, {}, std::string(command) + " P" + ToHex((uint16_t)pc), 1, w };
}

constexpr_workaround IOSimRec MakeQueryResponseProgress(const char *command, ProgressCode pc, IOSimRec::WorkFunc w = nullptr) {
    //    return { "Q0", { FormatReportProgressHook(command[0], pc) }, {}, std::string(command) + " P" + ToHex((uint16_t)pc), 1, w };
    return MakeQueryResponseProgressM(command, pc, { FormatReportProgressHook(command[0], pc) }, w);
}

constexpr_workaround IOSimRec MakeQueryResponseProgressToolChangeOpt(const char *command, ProgressCode pc, IOSimRec::WorkFunc w = nullptr) {
    return MakeQueryResponseProgressM(command, pc, { FormatReportProgressHook('x', pc) }, w);
}

constexpr_workaround IOSimRec MakeLogEntry(const char *logEntry) {
    return { .mock = { logEntry } };
}

constexpr_workaround IOSimRec MakeCommandWithoutBeginReport(const char *command, IOSimRec::WorkFunc w = nullptr) {
    return { command, {}, { "" }, std::string(command) + " A1", MMU2::heartBeatPeriod_ms + 1, w };
}

constexpr_workaround IOSimRec MakeQueryResponseError(const char *command, ErrorCode pc, IOSimRec::WorkFunc w = nullptr) {
    return { "Q0", { "IncrementMMUFails", "ButtonAvailable", FormatReportErrorHook(command[0], pc) }, {}, std::string(command) + " E" + ToHex((uint16_t)pc), 1, w };
}

constexpr_workaround IOSimRec MakeQueryResponseErrorWithMaintenance(const char *command, ErrorCode pc, IOSimRec::WorkFunc w = nullptr) {
    return { "Q0", { "TrackMaintenance", "IncrementMMUFails", "ButtonAvailable", FormatReportErrorHook(command[0], pc) }, {}, std::string(command) + " E" + ToHex((uint16_t)pc), 1, w };
}

constexpr_workaround IOSimRec MakeQueryResponseErrorNoIncMMUFails(const char *command, ErrorCode pc, IOSimRec::WorkFunc w = nullptr) {
    return { "Q0", { "ButtonAvailable", FormatReportErrorHook(command[0], pc) }, {}, std::string(command) + " E" + ToHex((uint16_t)pc), 1, w };
}

constexpr_workaround IOSimRec MakeQueryResponseErrorButton(const char *command, ErrorCode pc, uint16_t button, IOSimRec::WorkFunc w = nullptr) {
    return { "Q0", { FormatReportErrorHook(command[0], pc) }, {}, std::string(command) + " B" + ToHex(button), 1, w };
}

constexpr_workaround IOSimRec MakeAcceptButton(uint16_t button, IOSimRec::WorkFunc w = nullptr) {
    return { std::string("B") + ToHex(button), {}, {}, std::string("B") + ToHex(button) + " A", 1, w };
}

constexpr_workaround IOSimRec MakeQueryResponseFinished(const char *command, IOSimRec::WorkFunc w = nullptr) {
    return { "Q0", { "MakeSound", FormatEndReport(command[0]), "ScreenUpdateEnable" }, {}, std::string(command) + " F0", 1, w };
}

constexpr_workaround IOSimRec MakeQueryResponseFinishedToolChangeOpt(const char *command, IOSimRec::WorkFunc w = nullptr) {
    return { "Q0", {}, {}, std::string(command) + " F0", 1, w };
}

constexpr_workaround IOSimRec MakeQueryResponseToolChangeFinished(const char *command, IOSimRec::WorkFunc w = nullptr) {
    return { "Q0", { "TryLoadUnloadReporter::TryLoadUnloadReporter", "planner_any_moves", "TryLoadUnloadReporter::DumpToSerial", "IncrementMMUChanges", FormatEndReport(command[0]) }, {}, std::string(command) + " F0", 1, w };
}

constexpr_workaround IOSimRec MakeQueryResponseToolChangePrematureFinished(const char *command, ProgressCode pc, IOSimRec::WorkFunc w = nullptr) {
    return { "Q0", { "TryLoadUnloadReporter::TryLoadUnloadReporter", "planner_any_moves", "TryLoadUnloadReporter::DumpToSerial", "IncrementMMUChanges", FormatEndReport(command[0]), FormatReportProgressHook('x' /*command[0]*/, pc) }, {}, std::string(command) + " P" + ToHex((uint16_t)pc), 1, w };
}

constexpr_workaround IOSimRec MakeFSensorAccepted(uint8_t state, IOSimRec::WorkFunc w = nullptr) {
    if (state) {
        return { "f1", {}, {}, "f1 A", 1, w };
    } else {
        return { "f0", {}, {}, "f0 A", 1, w };
    }
}

constexpr_workaround IOSimRec MakeQueryResponseReadRegister(uint8_t addr, uint16_t value, uint32_t timeout = 1, IOSimRec::WorkFunc w = nullptr) {
    return { std::string("R") + ToHex(addr), {}, {}, std::string("R") + ToHex(addr) + " A" + ToHex((uint16_t)value), timeout, w };
}

constexpr_workaround IOSimRec MakeCommandAccepted(const char *command, const char *fullScreenMsg, IOSimRec::WorkFunc w = nullptr) {
    return { command, { fullScreenMsg, FormatBeginReport(command[0]) }, { "" }, std::string(command) + " A1", MMU2::heartBeatPeriod_ms + 1, w };
}

constexpr_workaround IOSimRec MakeCommandAccepted(const char *command, IOSimRec::WorkFunc w = nullptr) {
    return { command, { FormatBeginReport(command[0]) }, { "" }, std::string(command) + " A1", MMU2::heartBeatPeriod_ms + 1, w };
}

uint8_t selectorSlot = 5, idlerSlot = 5;

#define MakeRegistersQuery(finda, selector, idler, errors, pulley, bowden, timeout) \
    MakeQueryResponseReadRegister(0x08, finda),                                     \
        MakeQueryResponseReadRegister(0x1b, selector),                              \
        MakeQueryResponseReadRegister(0x1c, idler),                                 \
        MakeQueryResponseReadRegister(0x04, errors),                                \
        MakeQueryResponseReadRegister(0x1a, pulley),                                \
        MakeQueryResponseReadRegister(0x22, bowden, timeout)

#define MakeRegistersCommand(fsensor, finda, selector, idler, errors, pulley, bowden, timeout) \
    MakeFSensorAccepted(fsensor),                                                              \
        MakeQueryResponseReadRegister(0x08, finda),                                            \
        MakeQueryResponseReadRegister(0x1b, selector),                                         \
        MakeQueryResponseReadRegister(0x1c, idler),                                            \
        MakeQueryResponseReadRegister(0x04, errors),                                           \
        MakeQueryResponseReadRegister(0x1a, pulley),                                           \
        MakeQueryResponseReadRegister(0x22, bowden, timeout)

#define MakeInitialQuery(timeout) \
    { "Q0", {}, {}, "X0 F0", 1 }, \
        MakeRegistersQuery(0, 5, 5, 0, 0, 360, timeout)

/// The MMU does not answer, while \p ms pass
constexpr_workaround IOSimRec MakeNoResponse(uint32_t ms) {
    return { .incMs = ms };
}

/// The MMU answers the printer's handshake after a restart, as SimulateCommStart does
#define MakeRestartHandshake()                   \
    IOSimRec { "S0", {}, {}, "S0 A3", 1 },       \
        IOSimRec { "S1", {}, {}, "S1 A0", 1 },   \
        IOSimRec { "S2", {}, {}, "S2 A4", 1 },   \
        IOSimRec { "S3", {}, {}, "S3 A912", 1 }, \
        IOSimRec { "Wb", {}, {}, "Wb A", 1 },    \
        IOSimRec { "W14", {}, {}, "W14 A", 1 },  \
        IOSimRec { "f0", {}, {}, "f0 A", 1 }

/// The MMU restarts and reports \p finda, for a second
#define MakeRestartReportingFinda(finda)            \
    MakeRestartHandshake(),                         \
        IOSimRec { "Q0", {}, {}, "X0 F0", 1 },      \
        MakeQueryResponseReadRegister(0x08, finda), \
        MakeQueryResponseReadRegister(0x1b, 0),     \
        MakeQueryResponseReadRegister(0x1c, 5),     \
        MakeQueryResponseReadRegister(0x04, 0),     \
        MakeQueryResponseReadRegister(0x1a, 0),     \
        MakeQueryResponseReadRegister(0x22, 360, 1, [] { IncMillis(1'000); })

/// The MMU unloads the filament, the printer having relieved it from the extruder
#define MakeUnload(cmd)                                                                                                      \
    MakeCommandAccepted(cmd),                                                                                                \
        MakeQueryResponseProgress(cmd, ProgressCode::UnloadingToFinda, [] { MMU2::fs = MMU2::FilamentState::NOT_PRESENT; }), \
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),                                           \
        MakeQueryResponseProgress(cmd, ProgressCode::RetractingFromFinda),                                                   \
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),                                           \
        MakeQueryResponseFinished(cmd)

void SimulateQuery(MMU2::MMU2 &mmu) {
    IOSimStart({ MakeInitialQuery(1) });

    while (ioSimI != ioSim.cend()) {
        mmu.mmu_loop();
    }
}

TEST_CASE("Marlin::MMU2::MMU2 start", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
    MMU2::MMU2 mmu;
    SimulateCommStart(mmu);
    SimulateQuery(mmu);
}

void MMU2StartTimeoutStep(MMU2::MMU2 &mmu) {
    IncMillis(MMU2::linkLayerTimeout_ms);
    mmu.mmu_loop();
    CHECK(mmu2SerialSim.TxBuffMatchesCRC("S0"));
    mmu2SerialSim.txbuffQ.clear();
}

TEST_CASE("Marlin::MMU2::MMU2 start timeout", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
    MMU2::MMU2 mmu;
    mmu.Start();

    mockLog.Clear();
    for (size_t i = 0; i < MMU2::DropOutFilter::maxOccurrences - 1; ++i) {
        MMU2StartTimeoutStep(mmu);
        mockLog.expected.push_back("MMU2Serial::flush");
        REQUIRE(mockLog.log.size() == i + 1U);
    }
    // the last step should report an error - which has been broken before the unit tests btw. :)
    MMU2StartTimeoutStep(mmu);
    mockLog.expected.push_back("ButtonAvailable");
    static constexpr char reh[] = "ReportErrorHook(x, 32814)";
    mockLog.expected.push_back(reh);
    mockLog.expected.push_back(reh); // @TODO deduplicate error reporting

    // we should have an error screen reported
    REQUIRE(mockLog.log.size() >= MMU2::DropOutFilter::maxOccurrences + 1);
    // Bugs:
    // [ ] We have a problem - BeginReport hasn't been called (it should have, especially on MK4)
    // [ ] Currently, there is a minor bug that the ReportErrorHook gets called 2x (or even worse - many times in some scenarios)

    // Temporarily, deduplicate mockLog.log and expected until error reporting gets fixed (on 8bit primarily!)
    mockLog.DeduplicateLog();
    mockLog.DeduplicateExpected();

    CHECK(mockLog.MatchesExpected());

    // it should continue trying though
    MMU2StartTimeoutStep(mmu);
}

TEST_CASE("Marlin::MMU2::MMU2 preload", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
    SimulateCommStart(MMU2::mmu2);

    // issue a Preload command
    // since this is a blocking call, we need to prepare all the stuff around it
    static constexpr char cmd[] = "L0";
    IOSimStart({
        MakeInitialQuery(1),

        MakeCommandAccepted(cmd, "FullScreenMsgLoad"),
        MakeQueryResponseProgress(cmd, ProgressCode::EngagingIdler),
        MakeRegistersCommand(0, 0, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::FeedingToFinda),
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::RetractingFromFinda),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseFinished(cmd),
    });
    MMU2::mmu2.load_filament(0);
    CHECK(mockLog.MatchesExpected());
}

namespace {
bool user_aborts = false;
}

TEST_CASE("Marlin::MMU2::MMU2 preload aborted", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
    SimulateCommStart(MMU2::mmu2);

    // Nothing to abort: no operation runs and the MMU reports no error
    MMU2::mmu2.abort_operation();
    CHECK_FALSE(MMU2::mmu2.was_aborted());
    CHECK(std::ranges::find(mockLog.log, "power_off") == mockLog.log.end());

    user_aborts = false;
    error_screen_input = [] {
        if (user_aborts) {
            user_aborts = false;
            MMU2::mmu2.abort_operation();
        }
    };

    // The slot is empty: FINDA never triggers
    static constexpr char cmd[] = "L0";
    IOSimStart({
        MakeInitialQuery(1),

        MakeCommandAccepted(cmd, "FullScreenMsgLoad"),
        MakeQueryResponseProgress(cmd, ProgressCode::EngagingIdler),
        MakeRegistersCommand(0, 0, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::FeedingToFinda),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::ERRDisengagingIdler),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseErrorWithMaintenance(cmd, ErrorCode::FINDA_DIDNT_SWITCH_ON, [] { user_aborts = true; }),
        // The printer then waits for the reset MMU, which never answers
        MakeNoResponse(40'000),
    });
    CHECK_FALSE(MMU2::mmu2.load_filament(0));
    CHECK(MMU2::mmu2.was_aborted());
    // The MMU gets reset out of its error state, the printer then gives up waiting for it
    CHECK(std::ranges::find(mockLog.log, "power_off") != mockLog.log.end());
    CHECK(MMU2::mmu2.MMULastErrorCode() == ErrorCode::MMU_NOT_RESPONDING);

    error_screen_input = nullptr;
    // The MMU replies the aborted load did not get to must not reach the tests that follow
    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
}

void AbortOnUserRequest() {
    user_aborts = false;
    error_screen_input = [] {
        if (user_aborts) {
            user_aborts = false;
            MMU2::mmu2.abort_operation();
        }
    };
}

TEST_CASE("Marlin::MMU2::MMU2 preload aborted, FINDA released after the reset", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
    SimulateCommStart(MMU2::mmu2);
    AbortOnUserRequest();

    // The pulley stalls past FINDA
    static constexpr char cmd[] = "L0";
    IOSimStart({
        MakeInitialQuery(1),

        MakeCommandAccepted(cmd, "FullScreenMsgLoad"),
        MakeQueryResponseProgress(cmd, ProgressCode::FeedingToFinda),
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseError(cmd, ErrorCode::STALLED_PULLEY, [] { user_aborts = true; }),

        MakeRestartReportingFinda(0),
        MakeNoResponse(40'000),
    });
    CHECK_FALSE(MMU2::mmu2.load_filament(0));
    CHECK(MMU2::mmu2.was_aborted());
    error_screen_input = nullptr;

    INFO(mockLog.InfoText());
    // Nothing to retract: the FINDA state from before the reset does not count
    CHECK(std::ranges::find(mockLog.log, FormatBeginReport('U')) == mockLog.log.end());

    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
}

TEST_CASE("Marlin::MMU2::MMU2 unload aborted after the heater cooldown", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::AT_FSENSOR);
    SimulateCommStart(MMU2::mmu2);
    SetHotendTargetTemp(215);
    SetHotendCurrentTemp(215);
    AbortOnUserRequest();

    static constexpr char cmd[] = "U0";
    IOSimStart({
        MakeInitialQuery(1),

        MakeCommandAccepted(cmd),
        MakeQueryResponseProgress(cmd, ProgressCode::UnloadingToFinda),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseError(cmd, ErrorCode::FSENSOR_DIDNT_SWITCH_OFF),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        // The error screen waits until the heater gets turned off
        MakeQueryResponseError(cmd, ErrorCode::FSENSOR_DIDNT_SWITCH_OFF, [] { IncMillis(DEFAULT_SAFETYTIMER_TIME_MINS * 60 * 1000 + 1); }),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseError(cmd, ErrorCode::FSENSOR_DIDNT_SWITCH_OFF, [] { user_aborts = true; }),

        MakeRestartReportingFinda(1),
        MakeUnload(cmd),
        MakeNoResponse(40'000),
    });
    CHECK_FALSE(MMU2::mmu2.unload());
    CHECK(MMU2::mmu2.was_aborted());
    error_screen_input = nullptr;

    INFO(mockLog.InfoText());
    const auto cooldown = std::ranges::find(mockLog.log, "thermal_setTargetHotend(0)");
    REQUIRE(cooldown != mockLog.log.end());
    // The tip may be in the melt zone: the heater is restored before the filament is pulled
    const auto reheat = std::find(cooldown, mockLog.log.end(), "thermal_setTargetHotend(215)");
    REQUIRE(reheat != mockLog.log.end());
    CHECK(std::find(reheat, mockLog.log.end(), FormatReportProgressHook('U', ProgressCode::UnloadingToFinda)) != mockLog.log.end());
    CHECK(std::ranges::find(mockLog.log, FormatEndReport('U')) != mockLog.log.end());
    // The filament went back to the MMU: the nozzle must not stay marked as auto-retracted
    CHECK(MMU2::unload_finalized);

    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
}

TEST_CASE("Marlin::MMU2::MMU2 unload aborted, filament left in the extruder", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::AT_FSENSOR);
    SimulateCommStart(MMU2::mmu2);
    SetHotendTargetTemp(215);
    SetHotendCurrentTemp(215);
    AbortOnUserRequest();

    static constexpr char cmd[] = "U0";
    IOSimStart({
        MakeInitialQuery(1),

        MakeCommandAccepted(cmd),
        MakeQueryResponseProgress(cmd, ProgressCode::UnloadingToFinda),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseError(cmd, ErrorCode::FSENSOR_DIDNT_SWITCH_OFF, [] { user_aborts = true; }),

        // The MMU does not come back after the reset
        MakeNoResponse(40'000),
    });
    CHECK_FALSE(MMU2::mmu2.unload());
    CHECK(MMU2::mmu2.was_aborted());
    error_screen_input = nullptr;

    CHECK_FALSE(MMU2::unload_finalized);

    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
}

TEST_CASE("Marlin::MMU2::MMU2 error of the idle MMU aborted", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
    SimulateCommStart(MMU2::mmu2);
    AbortOnUserRequest();

    static constexpr char cmd[] = "X0";
    IOSimStart({
        MakeInitialQuery(MMU2::heartBeatPeriod_ms + 1),
        // The MMU repeats the error until it is resolved
        MakeQueryResponseError(cmd, ErrorCode::HOMING_SELECTOR_FAILED),
        MakeRegistersQuery(0, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseError(cmd, ErrorCode::HOMING_SELECTOR_FAILED, [] { user_aborts = true; }),
        MakeRestartReportingFinda(0),
    });
    for (int i = 0; i < 10'000 && ioSimI != ioSim.cend(); ++i) {
        MMU2::mmu2.mmu_loop();
    }
    error_screen_input = nullptr;

    INFO(mockLog.InfoText());
    CHECK(std::ranges::find(mockLog.log, FormatReportErrorHook('x', ErrorCode::HOMING_SELECTOR_FAILED)) != mockLog.log.end());
    // The reset closes the error screen, and the restarted MMU does not open it again
    CHECK(std::ranges::count(mockLog.log, "power_off") == 1);
    const auto reset = std::ranges::find(mockLog.log, "power_off");
    CHECK(std::find(mockLog.log.begin(), reset, FormatEndReport('X')) != reset);
    CHECK(std::find_if(reset, mockLog.log.end(), [](const std::string &s) { return s.starts_with("BeginReport("); }) == mockLog.log.end());
    CHECK(MMU2::mmu2.State() == MMU2::xState::Active);
    CHECK(MMU2::mmu2.MMULastErrorCode() == ErrorCode::OK);
    // No operation was running: the next one must not start as aborted
    CHECK_FALSE(MMU2::mmu2.was_aborted());

    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
}

TEST_CASE("Marlin::MMU2::MMU2 unload aborted after the heater was turned off", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::AT_FSENSOR);
    SimulateCommStart(MMU2::mmu2);
    SetHotendTargetTemp(215);
    SetHotendCurrentTemp(215);
    AbortOnUserRequest();

    static constexpr char cmd[] = "U0";
    IOSimStart({
        MakeInitialQuery(1),

        MakeCommandAccepted(cmd),
        MakeQueryResponseProgress(cmd, ProgressCode::UnloadingToFinda),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        // Something other than the MMU turns the heater off while the error screen waits
        MakeQueryResponseError(cmd, ErrorCode::FSENSOR_DIDNT_SWITCH_OFF, [] { SetHotendTargetTemp(0); }),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseError(cmd, ErrorCode::FSENSOR_DIDNT_SWITCH_OFF, [] { user_aborts = true; }),

        MakeRestartReportingFinda(1),
        MakeUnload(cmd),
        MakeNoResponse(40'000),
    });
    CHECK_FALSE(MMU2::mmu2.unload());
    CHECK(MMU2::mmu2.was_aborted());
    error_screen_input = nullptr;

    INFO(mockLog.InfoText());
    const auto heated = std::ranges::find(mockLog.log, "SetHotendTargetTemp(215)");
    const auto turned_off = std::find(heated, mockLog.log.end(), "SetHotendTargetTemp(0)");
    REQUIRE(turned_off != mockLog.log.end());
    // The tip may be in the melt zone: the heater is restored before the filament is pulled
    const auto reheat = std::find(turned_off, mockLog.log.end(), "thermal_setTargetHotend(215)");
    REQUIRE(reheat != mockLog.log.end());
    CHECK(std::find(reheat, mockLog.log.end(), FormatReportProgressHook('U', ProgressCode::UnloadingToFinda)) != mockLog.log.end());

    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
}

TEST_CASE("Marlin::MMU2::MMU2 abort pressed again while the MMU restarts", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::AT_FSENSOR);
    SimulateCommStart(MMU2::mmu2);
    SetHotendTargetTemp(215);
    SetHotendCurrentTemp(215);

    // The error screen stays up until the retraction starts: the user presses Abort again while the MMU restarts
    user_aborts = false;
    static bool aborted_once;
    aborted_once = false;
    error_screen_input = [] {
        if (user_aborts && (!aborted_once || MMU2::mmu2.State() != MMU2::xState::Active)) {
            aborted_once = true;
            MMU2::mmu2.abort_operation();
        }
    };

    static constexpr char cmd[] = "U0";
    IOSimStart({
        MakeInitialQuery(1),

        MakeCommandAccepted(cmd),
        MakeQueryResponseProgress(cmd, ProgressCode::UnloadingToFinda),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseError(cmd, ErrorCode::FSENSOR_DIDNT_SWITCH_OFF, [] { user_aborts = true; }),

        MakeRestartReportingFinda(1),
        MakeUnload(cmd),
        MakeNoResponse(40'000),
    });
    CHECK_FALSE(MMU2::mmu2.unload());
    CHECK(MMU2::mmu2.was_aborted());
    error_screen_input = nullptr;
    user_aborts = false;

    INFO(mockLog.InfoText());
    CHECK(std::ranges::count(mockLog.log, "power_off") == 1);
    // The retraction after the restart still runs
    const auto reset = std::ranges::find(mockLog.log, "power_off");
    CHECK(std::find(reset, mockLog.log.end(), FormatReportProgressHook('U', ProgressCode::UnloadingToFinda)) != mockLog.log.end());

    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
}

TEST_CASE("Marlin::MMU2::MMU2 unload", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::AT_FSENSOR);
    SimulateCommStart(MMU2::mmu2);
    static constexpr char cmd[] = "U0";
    IOSimStart({
        MakeInitialQuery(1),

        MakeCommandAccepted(cmd),
        MakeLogEntry("MakeSound"),

        MakeQueryResponseProgress(cmd, ProgressCode::EngagingIdler),
        MakeRegistersCommand(1, 1, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::UnloadingToFinda),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::UnloadingToFinda, []() { MMU2::fs = MMU2::FilamentState::NOT_PRESENT; }),
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::RetractingFromFinda),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::DisengagingIdler),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseFinished(cmd),
    });
    MMU2::mmu2.unload();
    // ReportErrorHook would have been called multiple times if the code didn't have a protection against it
    // -> remove duplicit consecutive records in the expected sequence ;)
    mockLog.DeduplicateExpected();
    mockLog.DeduplicateLog();
    CHECK(mockLog.MatchesExpected());
}

TEST_CASE("Marlin::MMU2::MMU2 unload failed", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::AT_FSENSOR);
    SimulateCommStart(MMU2::mmu2);

    static constexpr char cmd[] = "U0";
    IOSimStart({
        MakeInitialQuery(1),

        MakeCommandAccepted(cmd),
        MakeLogEntry("MakeSound"),

        MakeQueryResponseProgress(cmd, ProgressCode::EngagingIdler),
        MakeRegistersQuery(1, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::UnloadingToFinda, []() { MMU2::fs = MMU2::FilamentState::NOT_PRESENT; }),
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::UnloadingToFinda),
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::ERRDisengagingIdler),
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseErrorWithMaintenance(cmd, ErrorCode::FINDA_DIDNT_SWITCH_OFF),
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),

        // press middle button and resolve the error - we can fake it through MMU communication
        MakeQueryResponseErrorButton(cmd, ErrorCode::FINDA_DIDNT_SWITCH_OFF, 1),
        // after button gets received from the MMU, registers are queried
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        // next, the button gets sent back to the MMU - need to ack-it
        MakeAcceptButton(1),
        // after the button, registers are queried again
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),

        MakeQueryResponseProgress(cmd, ProgressCode::ERREngagingIdler),
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),

        // let it finish normally
        MakeQueryResponseProgress(cmd, ProgressCode::UnloadingToFinda),
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::RetractingFromFinda),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::DisengagingIdler),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseFinished(cmd),
    });
    MMU2::mmu2.unload();
    mockLog.DeduplicateLog();
    mockLog.DeduplicateExpected();
    INFO(mockLog.InfoText());
    CHECK(mockLog.MatchesExpected());
}

TEST_CASE("Marlin::MMU2::MMU2 cut", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
    SimulateCommStart(MMU2::mmu2);

    static constexpr char cmd[] = "K0";
    IOSimStart({
        MakeInitialQuery(1),

        MakeCommandAccepted(cmd, "FullScreenMsgCut"),
        MakeQueryResponseProgress(cmd, ProgressCode::SelectingFilamentSlot),
        MakeRegistersCommand(0, 0, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::FeedingToFinda),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::RetractingFromFinda),
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::PreparingBlade),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::PushingFilament),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::DisengagingIdler),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::PerformingCut),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::Homing),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::ReturningSelector),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseFinished(cmd),
    });
    MMU2::mmu2.cut_filament(0, true);
    mockLog.DeduplicateExpected();
    mockLog.DeduplicateLog();
    CHECK(mockLog.MatchesExpected());
}

TEST_CASE("Marlin::MMU2::MMU2 eject", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
    SimulateCommStart(MMU2::mmu2);

    static constexpr char cmd[] = "E0";
    IOSimStart({
        MakeInitialQuery(1),

        MakeCommandAccepted(cmd, "FullScreenMsgEject"),
        MakeQueryResponseProgress(cmd, ProgressCode::ParkingSelector),
        MakeRegistersCommand(0, 0, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::EngagingIdler),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::EjectingFilament),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::ERRDisengagingIdler),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),

        MakeQueryResponseErrorNoIncMMUFails(cmd, ErrorCode::FILAMENT_EJECTED),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),

        // press middle button - filament eject has been completed
        MakeQueryResponseErrorButton(cmd, ErrorCode::FILAMENT_EJECTED, 1),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeAcceptButton(1),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),

        MakeQueryResponseFinished(cmd),
    });
    MMU2::mmu2.eject_filament(0, true);
    mockLog.DeduplicateExpected();
    mockLog.DeduplicateLog();
    CHECK(mockLog.MatchesExpected());
}

TEST_CASE("Marlin::MMU2::MMU2 toolchange", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
    SimulateCommStart(MMU2::mmu2);

    // @@TODO need to setup the "extruder" index in mmu2 - that's also a bug ;)
    SetMarlinIsPrinting(true);

    static constexpr char cmd[] = "T0";
    IOSimStart({
        MakeInitialQuery(1),

        MakeCommandAccepted(cmd),
        MakeQueryResponseProgress(cmd, ProgressCode::EngagingIdler),
        MakeRegistersCommand(0, 0, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::FeedingToFinda),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::FeedingToBondtech),
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::FeedingToFSensor, []() { MMU2::fs = MMU2::FilamentState::AT_FSENSOR; }),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseToolChangePrematureFinished(cmd, ProgressCode::FeedingToNozzle),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgressToolChangeOpt(cmd, ProgressCode::DisengagingIdler),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),

        // need to hand-craft the terminal stage of toolchange, the sequence of steps is different from other operations
        // several finished records
        MakeQueryResponseFinishedToolChangeOpt(cmd),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseFinishedToolChangeOpt(cmd),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseFinishedToolChangeOpt(cmd),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
    });

    MMU2::mmu2.tool_change(0);

    // The toolchange call finishes before the MMU actually accomplished the task
    // - we need to wait for it here to pick up all the relevant procedure steps
    // But, it needs to be hidden inside the toolchange command-in-progress guard somehow or workaround the fact in the unit tests
    // Therefore there are MakeQueryResponseFinished2 which report the progress as if we were out of an active command.
    // Note: this only applies to unit tests. In reality, while the Idler is being disengaged, the printer is pushing filament into the nozzle
    CHECK(MMU2::mmu2.manage_response(true, true));

    mockLog.DeduplicateExpected();
    mockLog.DeduplicateLog();
    CHECK(mockLog.MatchesExpected());
}

TEST_CASE("Marlin::MMU2::MMU2 automatic retries cancelled", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
    SimulateCommStart(MMU2::mmu2);
    MMU2::error_screen_offers_retry = true;
    // Skips the unload before the tool change
    SetMarlinIsPrinting(true);

    static constexpr char cmd[] = "T0";
    IOSimStart({
        MakeInitialQuery(1),

        MakeCommandAccepted(cmd),
        MakeQueryResponseProgress(cmd, ProgressCode::EngagingIdler),
        MakeRegistersCommand(0, 0, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::FeedingToFinda),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseError(cmd, ErrorCode::FINDA_DIDNT_SWITCH_ON),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),

        // The printer presses Retry by itself
        MakeAcceptButton(1),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::FeedingToFinda, [] {
            REQUIRE(MMU2::mmu2.is_auto_retrying());
            MMU2::mmu2.cancel_auto_retries();
            CHECK(MMU2::mmu2.logic.RetryAttempts() == 0);
        }),

        // and the retry succeeds, finishing the tool change early
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::FeedingToBondtech),
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::FeedingToFSensor, []() { MMU2::fs = MMU2::FilamentState::AT_FSENSOR; }),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseToolChangePrematureFinished(cmd, ProgressCode::FeedingToNozzle),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
    });

    CHECK(MMU2::mmu2.tool_change(0));
    // The operations that follow get their automatic retries again
    CHECK(MMU2::mmu2.logic.RetryAttempts() == MMU2::MAX_RETRIES);

    SetMarlinIsPrinting(false);
    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
}

TEST_CASE("Marlin::MMU2::MMU2 unload with preheat", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::AT_FSENSOR);
    SimulateCommStart(MMU2::mmu2);

    SetHotendTargetTemp(215);
    mockLog.expected.push_back("SetHotendTargetTemp(215)");
    static constexpr char cmd[] = "U0";
    IOSimStart({
        MakeInitialQuery(MMU2::heartBeatPeriod_ms + 1),

        MakeLogEntry("BeginReport(U, 1)"),

        // heat up POC
        MakeLogEntry("ReportProgressHook(U, 37)"),
        MakeQueryResponseProgressM("X0", ProgressCode::OK, { "SetHotendCurrentTemp(50)" }, []() { SetHotendCurrentTemp(50); }),
        MakeRegistersQuery(1, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeLogEntry("ReportProgressHook(U, 37)"),
        MakeQueryResponseProgressM("X0", ProgressCode::OK, { "SetHotendCurrentTemp(100)" }, []() { SetHotendCurrentTemp(100); }),
        MakeRegistersQuery(1, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeLogEntry("ReportProgressHook(U, 37)"),
        MakeQueryResponseProgressM("X0", ProgressCode::OK, { "SetHotendCurrentTemp(150)" }, []() { SetHotendCurrentTemp(150); }),
        MakeRegistersQuery(1, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeLogEntry("ReportProgressHook(U, 37)"),
        MakeQueryResponseProgressM("X0", ProgressCode::OK, { "SetHotendCurrentTemp(200)" }, []() { SetHotendCurrentTemp(200); }),
        MakeRegistersQuery(1, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeLogEntry("ReportProgressHook(U, 37)"),
        MakeQueryResponseProgressM("X0", ProgressCode::OK, { "SetHotendCurrentTemp(215)" }, []() { SetHotendCurrentTemp(215); }),
        MakeRegistersQuery(1, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeLogEntry("ReportProgressHook(U, 37)"),

        MakeCommandWithoutBeginReport(cmd),
        MakeLogEntry("MakeSound"),

        //        MakeRegistersCommand(1, 1, 5, 5, 0, 0, MMU2::heartBeatPeriod + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::EngagingIdler),
        MakeRegistersCommand(1, 1, 5, 5, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::UnloadingToFinda),
        MakeRegistersCommand(1, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::UnloadingToFinda, []() { MMU2::fs = MMU2::FilamentState::NOT_PRESENT; }),
        MakeRegistersCommand(0, 1, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::RetractingFromFinda),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseProgress(cmd, ProgressCode::DisengagingIdler),
        MakeRegistersCommand(0, 0, 0, 0, 0, 0, 360, MMU2::heartBeatPeriod_ms + 1),
        MakeQueryResponseFinished(cmd),
    });
    MMU2::mmu2.unload();
    // ReportErrorHook would have been called multiple times if the code didn't have a protection against it
    // -> remove duplicit consecutive records in the expected sequence ;)
    mockLog.DeduplicateExpected();
    mockLog.DeduplicateLog();
    CHECK(mockLog.MatchesExpected());
}

TEST_CASE("Marlin::MMU2::MMU2 stealth mode limits", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
    MMU2::MMU2 mmu; // not started, nothing gets sent to the MMU

    const auto value_of = [&](MMU2::Register address) {
        for (size_t i = 0; i < mmu.stealth_limited_registers.size(); ++i) {
            if (mmu.stealth_limited_registers[i].address == address) {
                return mmu.stealth_limited_value(i);
            }
        }
        FAIL("not a stealth limited register");
        return uint16_t {};
    };

    mmu.WriteRegister((uint8_t)MMU2::Register::Pulley_Load_Feedrate, 140);
    mmu.WriteRegister((uint8_t)MMU2::Register::Pulley_Slow_Feedrate, 50);
    CHECK(value_of(MMU2::Register::Pulley_Load_Feedrate) == 140);

    mmu.set_stealth_mode(true);
    CHECK(value_of(MMU2::Register::Pulley_Load_Feedrate) == 95);
    CHECK(value_of(MMU2::Register::Selector_Nominal_Feedrate) == 45);
    CHECK(mmu.logic.PulleySlowFeedRate() == 20);

    // slower than the default is kept
    mmu.WriteRegister((uint8_t)MMU2::Register::Pulley_Load_Feedrate, 60);
    CHECK(value_of(MMU2::Register::Pulley_Load_Feedrate) == 60);

    mmu.set_stealth_mode(false);
    CHECK(value_of(MMU2::Register::Pulley_Load_Feedrate) == 60);
    CHECK(mmu.logic.PulleySlowFeedRate() == 50);
}

TEST_CASE("Marlin::MMU2::MMU2 stealth mode pending", "[Marlin][MMU2]") {
    InitEnvironment(MMU2::FilamentState::NOT_PRESENT);
    MMU2::MMU2 mmu; // not started, so it cannot take any writes

    SECTION("nothing requested") {
        // the MMU defaults suit both modes, nothing to write even into an unreachable MMU
        mmu.set_stealth_mode(true);
        mmu.flush_stealth_limits();
        CHECK_FALSE(mmu.stealth_limits_pending);
    }

    SECTION("requested") {
        mmu.WriteRegister((uint8_t)MMU2::Register::Pulley_Load_Feedrate, 140);
        mmu.set_stealth_mode(true);
        CHECK(mmu.stealth_limits_pending);

        // still unreachable, kept for the next command
        mmu.flush_stealth_limits();
        CHECK(mmu.stealth_limits_pending);
    }
}
