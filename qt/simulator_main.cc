#include "accelerometer_handler.hh"
#include "active_time_recorder.hh"
#include "application_state.hh"
#include "ble_connection.hh"
#include "ble_server_qt.hh"
#include "clock_handler.hh"
#include "demo_app.hh"
#include "filesystem.hh"
#include "gadget_bridge.hh"
#include "hal/i_display_brightness.hh"
#include "hal/i_wakeup_histogram.hh"
#include "hal/i_watchdog.hh"
#include "hourly_histogram.hh"
#include "hourly_histogram_enabler.hh"
#include "input.hh"
#include "job_pool_thread.hh"
#include "messages.hh"
#include "navigation_handler.hh"
#include "nvm_host.hh"
#include "ota_updater.hh"
#include "ota_updater_host.hh"
#include "post_office.hh"
#include "simulator_mainwindow.hh"
#include "storage.hh"
#include "track_recorder.hh"
#include "user_interface.hh"
#include "version.hh"
#include "vibrator_handler.hh"
#include "workout_handler.hh"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>
#include <array>
#include <memory>

namespace
{

// As on the target, with a made up address
constexpr auto kUpdateInstructions = "Connect to Bangle.js akelito\n"
                                     "C0:FF:EE:12:34:56\n"
                                     "with nRF Connect Device Manager and send firmware";

// The simulator has no backlight
class NoBacklight : public hal::IDisplayBrightness
{
public:
    void SetBrightness(uint8_t) final
    {
    }
};

// ... or watchdog
class NoWatchdog : public hal::IWatchdog
{
public:
    void Pet() final
    {
    }
};

} // namespace

int
main(int argc, char* argv[])
{
    QApplication a(argc, argv);
    QCommandLineParser parser;

    parser.addOptions({
        {"screenshot", "Save a screenshot of the window after a second, and exit", "file"},
        {{"b", "ble"}, "Use real BLE (e.g., for Gadgetbridge) instead of the demo mode"},
    });
    parser.process(a);

    const auto use_ble = parser.isSet("ble");

    ApplicationState application_state;
    PostOffice<MSG::AllMessages> post_office;

    application_state.Set<AS::software_version>(kSoftwareVersion);

    // Loads the settings, so first. In the current directory, as in radbuzz
    NvmHost nvm("nvm.txt");
    auto storage = std::make_unique<Storage>(application_state, nvm);

    Filesystem filesystem("./app_data");
    auto track_recorder = std::make_unique<TrackRecorder>(application_state, filesystem);

    // Before demo mode is set, so that it's a change for the demo
    auto demo_app = std::make_unique<DemoApp>(application_state, post_office);

    application_state.Set<AS::demo_mode>(!use_ble);

    OtaUpdaterHost host_ota_updater(false, kUpdateInstructions);
    MainWindow window(application_state, post_office, host_ota_updater);

    // All BLE handling in the same context. The connection first, since it starts the server
    std::unique_ptr<BleServerQt> ble_server;
    std::unique_ptr<JobPoolThread> ble_pool;
    if (use_ble)
    {
        // Gadgetbridge recognizes the device as a Bangle.js from the name prefix
        ble_server = std::make_unique<BleServerQt>("Bangle.js akelito_qt");
        ble_pool = std::make_unique<JobPoolThread>();
        ble_pool->AttachPooledThread(
            std::make_unique<BleConnection>(*ble_server, application_state));
        // E.g., tracks recorded in demo mode
        ble_pool->AttachPooledThread(std::make_unique<GadgetBridge>(
            *ble_server,
            application_state,
            post_office,
            GadgetBridgeTracks::Storage {.filesystem = filesystem,
                                         .directory = TrackRecorder::kTracksDirectory,
                                         .extension = TrackRecorder::kExtension}));
    }

    // The wakeups are made up, see wakeup_histogram_qt
    HourlyHistogram touch_armed_histogram;
    const std::array<DebugHistogram, 2> debug_histograms {{
        {"Wakeups", hal::WakeupHistogram()},
        {"Armed s", touch_armed_histogram},
    }};

    auto job_pool = std::make_unique<JobPoolThread>();
    auto input = std::make_unique<Input>(
        window.GetButtonGpio(), window.GetTouch(), application_state, post_office);
    auto backlight = std::make_unique<NoBacklight>();

    NoWatchdog watchdog;

    auto user_interface = std::make_unique<UserInterface>(window.GetDisplay(),
                                                          *backlight,
                                                          application_state,
                                                          post_office,
                                                          host_ota_updater,
                                                          debug_histograms);

    job_pool->AttachPooledThread(std::move(storage));
    job_pool->AttachPooledThread(std::make_unique<ClockHandler>(application_state, post_office));
    job_pool->AttachPooledThread(std::move(demo_app));
    job_pool->AttachPooledThread(std::make_unique<WorkoutHandler>(application_state));
    job_pool->AttachPooledThread(
        std::make_unique<OtaUpdater>(host_ota_updater, watchdog, application_state, post_office));
    job_pool->AttachPooledThread(std::make_unique<VibratorHandler>(
        window.GetVibrationMotor(), application_state, post_office));
    job_pool->AttachPooledThread(
        std::make_unique<NavigationHandler>(application_state, post_office));
    job_pool->AttachPooledThread(std::make_unique<AccelerometerHandler>(
        window.GetAccelerometer(), application_state, post_office));
    job_pool->AttachPooledThread(
        std::make_unique<ActiveTimeRecorder<AS::screen_touch_unlock_armed>>(application_state,
                                                                            touch_armed_histogram));
    job_pool->AttachPooledThread(std::make_unique<HourlyHistogramEnabler>(
        application_state,
        HourlyHistogramEnabler::Histograms {hal::WakeupHistogram(), touch_armed_histogram}));

    input->Start("input");
    user_interface->Start("user_interface");
    job_pool->Start("job_pool");
    host_ota_updater.Start("ota_updater_host");
    track_recorder->Start("track_recorder");
    if (ble_pool)
    {
        ble_pool->Start("ble");
    }

    window.show();

    if (parser.isSet("screenshot"))
    {
        // E.g., for agents running with QT_QPA_PLATFORM=offscreen
        QTimer::singleShot(1s, [&window, file = parser.value("screenshot")]() {
            window.grab().save(file);
            QApplication::quit();
        });
    }

    auto out = QApplication::exec();

    // Workaround a hang on exit. The target application never exits
    exit(0);

    return out;
}
