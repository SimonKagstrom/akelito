#include "accelerometer_handler.hh"
#include "active_time_recorder.hh"
#include "adc_voltmeter_zephyr.hh"
#include "application_state.hh"
#include "application_validator.hh"
#include "backlight_power_link.hh"
#include "battery_monitor.hh"
#include "ble_connection.hh"
#include "ble_server_zephyr.hh"
#include "button_debouncer.hh"
#include "clock_handler.hh"
#include "display_lpm013m126.hh"
#include "filesystem.hh"
#include "gadget_bridge.hh"
#include "gpio_zephyr.hh"
#include "gps_reader.hh"
#include "hal/i_wakeup_histogram.hh"
#include "hourly_histogram.hh"
#include "hourly_histogram_enabler.hh"
#include "i2c_zephyr.hh"
#include "idle_watchdog_zephyr.hh"
#include "input.hh"
#include "job_pool_thread.hh"
#include "kx022.hh"
#include "messages.hh"
#include "night_mode_handler.hh"
#include "nvm_zephyr.hh"
#include "ota_updater.hh"
#include "ota_updater_mcumgr_zephyr.hh"
#include "post_office.hh"
#include "pwm_display_brightness.hh"
#include "pwm_zephyr.hh"
#include "storage.hh"
#include "touch_cst8xx.hh"
#include "track_recorder.hh"
#include "uart_zephyr.hh"
#include "user_interface.hh"
#include "version.hh"
#include "vibrator_handler.hh"
#include "workout_handler.hh"

#include <array>
#include <cmsis_core.h>
#include <memory>
#include <zephyr/devicetree.h>
#include <zephyr/dfu/mcuboot.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/storage/flash_map.h>

namespace
{

#define LCD_NODE   DT_NODELABEL(lcd)
#define TOUCH_NODE DT_NODELABEL(touch)
#define USER_NODE  DT_PATH(zephyr_user)

const spi_dt_spec kLcdSpi =
    SPI_DT_SPEC_GET(LCD_NODE, SPI_OP_MODE_CONTROLLER | SPI_WORD_SET(8) | SPI_TRANSFER_MSB);
const gpio_dt_spec kLcdDisp = GPIO_DT_SPEC_GET(LCD_NODE, disp_gpios);
const pwm_dt_spec kLcdExtcomin = PWM_DT_SPEC_GET_BY_NAME(USER_NODE, extcomin);
const i2c_dt_spec kTouchI2c = I2C_DT_SPEC_GET(TOUCH_NODE);
const gpio_dt_spec kTouchIrq = GPIO_DT_SPEC_GET(TOUCH_NODE, irq_gpios);
const pwm_dt_spec kBacklight = PWM_DT_SPEC_GET_BY_NAME(USER_NODE, backlight);
const pwm_dt_spec kVibration = PWM_DT_SPEC_GET_BY_NAME(USER_NODE, vibration);
const gpio_dt_spec kButton = GPIO_DT_SPEC_GET(USER_NODE, button_gpios);
const gpio_dt_spec kCharging = GPIO_DT_SPEC_GET(USER_NODE, charging_gpios);
const gpio_dt_spec kChargeComplete = GPIO_DT_SPEC_GET(USER_NODE, charge_complete_gpios);
const adc_dt_spec kBatteryAdc = ADC_DT_SPEC_GET_BY_NAME(USER_NODE, battery);
const i2c_dt_spec kAccel = {.bus = DEVICE_DT_GET(DT_PHANDLE(USER_NODE, accel_i2c)), .addr = 0x1e};
const gpio_dt_spec kAccelIrq = GPIO_DT_SPEC_GET(USER_NODE, accel_int_gpios);
const gpio_dt_spec kGpsPower = GPIO_DT_SPEC_GET(USER_NODE, gps_power_gpios);
const device* const kGpsUart = DEVICE_DT_GET(DT_PHANDLE(USER_NODE, gps_uart));
// Around 130 ms at 9600 baud
constexpr size_t kGpsDmaBufferSize = 128;

// GND-[1M]-P0.03-[3M]-VBAT
constexpr uint32_t kBatteryDividerRatio = 4;

// Without progress, since anyone can upload during an update
constexpr auto kOtaTimeout = 10min;

} // namespace

int
main()
{
    // On the heap, since the main stack is small and these grow with the application
    auto application_state = std::make_unique<ApplicationState>();
    auto post_office = std::make_unique<PostOffice<MSG::AllMessages>>();

    application_state->Set<AS::software_version>(kSoftwareVersion);

    // Loads the settings, so first
    auto nvm = std::make_unique<NvmZephyr>(PARTITION_ID(nvm_partition));
    auto storage = std::make_unique<Storage>(*application_state, *nvm);

    // On the external flash, mounted (and formatted the first time) by Zephyr from the devicetree
    auto filesystem = std::make_unique<Filesystem>("/lfs");
    auto track_recorder = std::make_unique<TrackRecorder>(*application_state, *filesystem);

    auto display = std::make_unique<DisplayLpm013m126>(kLcdSpi, kLcdDisp, kLcdExtcomin);
    auto backlight_pwm = std::make_unique<PwmZephyr>(kBacklight);
    auto pwm_backlight = std::make_unique<PwmDisplayBrightness>(*backlight_pwm);
    // EXTCOMIN at the full rate only with the backlight, where the VCOM inversion is visible
    auto backlight = std::make_unique<BacklightPowerLink>(*pwm_backlight, *display);
    auto vibrator_pwm = std::make_unique<PwmZephyr>(kVibration);
    auto button_gpio = std::make_unique<GpioZephyr>(kButton, GpioZephyr::Direction::kInput);
    auto touch = std::make_unique<TouchCst8xx>(DEVICE_DT_GET(TOUCH_NODE), kTouchI2c, kTouchIrq);
    auto battery_voltmeter = std::make_unique<AdcVoltmeterZephyr>(kBatteryAdc);
    auto charging_gpio = std::make_unique<GpioZephyr>(kCharging, GpioZephyr::Direction::kInput);
    auto charge_complete_gpio =
        std::make_unique<GpioZephyr>(kChargeComplete, GpioZephyr::Direction::kInput);
    auto accel_i2c = std::make_unique<I2cZephyr<Kx022::kMaxReadLength>>(kAccel.bus);
    auto accel_irq_gpio = std::make_unique<GpioZephyr>(kAccelIrq, GpioZephyr::Direction::kInput);
    auto accelerometer = std::make_unique<Kx022>(*accel_i2c, *accel_irq_gpio, kAccel.addr);

    auto gps_power_gpio = std::make_unique<GpioZephyr>(kGpsPower, GpioZephyr::Direction::kOutput);
    auto gps_uart = std::make_unique<UartZephyr>(kGpsUart, kGpsDmaBufferSize);

    auto button_debouncer = std::make_unique<ButtonDebouncer>();
    auto button = button_debouncer->AddButton(std::move(button_gpio));

    // Temporary, to check the power use: the CPU wakeups, and the seconds the touch screen waits
    // for a double tap
    auto touch_armed_histogram = std::make_unique<HourlyHistogram>();
    const std::array<DebugHistogram, 2> debug_histograms {{
        {"Wakeups", hal::WakeupHistogram()},
        {"Armed s", *touch_armed_histogram},
    }};

    // Gadgetbridge recognizes the device as a Bangle.js from the name prefix
    auto ble_server = std::make_unique<BleServerZephyr>("Bangle.js akelito");
    // Before the BLE server is started
    auto mcumgr_ota_updater = std::make_unique<OtaUpdaterMcumgrZephyr>(*ble_server);

    auto input = std::make_unique<Input>(*button, *touch, *application_state, *post_office);
    auto user_interface = std::make_unique<UserInterface>(*display,
                                                          *backlight,
                                                          *application_state,
                                                          *post_office,
                                                          *mcumgr_ota_updater,
                                                          debug_histograms);

    auto job_pool = std::make_unique<JobPoolThread>();
    job_pool->AttachPooledThread(std::move(storage));
    job_pool->AttachPooledThread(std::make_unique<ClockHandler>(*application_state, *post_office));
    job_pool->AttachPooledThread(
        std::make_unique<VibratorHandler>(*vibrator_pwm, *application_state, *post_office));
    job_pool->AttachPooledThread(std::make_unique<BatteryMonitor>(*battery_voltmeter,
                                                                  kBatteryDividerRatio,
                                                                  *charging_gpio,
                                                                  *charge_complete_gpio,
                                                                  *application_state));
    job_pool->AttachPooledThread(
        std::make_unique<AccelerometerHandler>(*accelerometer, *application_state, *post_office));
    job_pool->AttachPooledThread(std::make_unique<NightModeHandler>(*application_state));
    job_pool->AttachPooledThread(
        std::make_unique<GpsReader>(*gps_uart, *gps_power_gpio, *application_state));
    job_pool->AttachPooledThread(std::make_unique<WorkoutHandler>(*application_state));
    job_pool->AttachPooledThread(std::make_unique<OtaUpdater>(
        *mcumgr_ota_updater, *application_state, *post_office, kOtaTimeout));
    job_pool->AttachPooledThread(
        std::make_unique<ApplicationValidator>(*application_state, *post_office));
    // Temporary, to check the power use
    job_pool->AttachPooledThread(
        std::make_unique<ActiveTimeRecorder<AS::screen_touch_unlock_armed>>(
            *application_state, *touch_armed_histogram));
    job_pool->AttachPooledThread(std::make_unique<HourlyHistogramEnabler>(
        *application_state,
        HourlyHistogramEnabler::Histograms {hal::WakeupHistogram(), *touch_armed_histogram}));

    // All BLE handling in the same context. The connection first, since it starts the server
    auto ble_pool = std::make_unique<JobPoolThread>();
    ble_pool->AttachPooledThread(std::make_unique<BleConnection>(*ble_server, *application_state));
    ble_pool->AttachPooledThread(std::make_unique<GadgetBridge>(
        *ble_server,
        *application_state,
        *post_office,
        GadgetBridgeTracks::Storage {.filesystem = *filesystem,
                                     .directory = TrackRecorder::kTracksDirectory,
                                     .extension = TrackRecorder::kExtension}));

    // Cleared by the driver, so blank until the UI has drawn
    display->Enable();

    button_debouncer->Start("button_debouncer", 1024);
    input->Start("input");
    // LVGL renders on this stack. A guess, to measure on the watch
    user_interface->Start("user_interface", 6144);
    job_pool->Start("job_pool");
    // A guess, for the JSON parsing and the tracks. To measure on the watch
    ble_pool->Start("ble", os::ThreadCore::kCore0, os::ThreadPriority::kNormal, 4096);
    // A guess, for littlefs. To measure on the watch
    track_recorder->Start("track_recorder", 4096);

    // MCUboot has started the watchdog. A new image isn't petted until it's confirmed, so if it
    // doesn't work, the watchdog resets it and MCUboot rolls it back
    if (boot_is_img_confirmed())
    {
        StartIdleWatchdogPetting();
    }

    // Temporary, to find power drains. The debugger's halting debug enable is cleared only by a
    // power-on reset, so this shows whether a debugger session has left debug mode on
    while (true)
    {
        application_state->Set<AS::debugger_attached>(
            (CoreDebug->DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk) != 0);
        os::SuspendThread(os::GetCurrentThread());
    }
}
