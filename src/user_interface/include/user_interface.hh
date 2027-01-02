#pragma once

#include "application_state.hh"
#include "base_thread.hh"
#include "debug_histogram.hh"
#include "hal/i_display_brightness.hh"
#include "hal/i_input.hh"
#include "hal/i_ota_updater.hh"
#include "hal/i_row_display.hh"
#include "i_display_properties.hh"
#include "messages.hh"
#include "post_office.hh"
#include "screen_dragger.hh"
#include "screen_slide.hh"
#include "screen_stack.hh"
#include "sliding_display.hh"

#include <array>
#include <lvgl.h>
#include <memory>
#include <optional>
#include <span>
#include <vector>

class CalendarScreen;
class IncomingCallScreen;
class Indicators;
class MessageScreen;
class NightScreen;
class SettingsScreen;
class UpdateScreen;
class WorkoutModeScreen;

class UserInterface : public os::BaseThread
{
public:
    /**
     * @param ota_updater for the instructions on the update screen
     * @param histograms shown with the button on the clock screen. Must outlive this
     */
    UserInterface(hal::IRowDisplay& display,
                  hal::IDisplayBrightness& backlight,
                  ApplicationState& state,
                  PostOffice<MSG::AllMessages>& post_office,
                  hal::IOtaUpdater& ota_updater,
                  std::span<const DebugHistogram> histograms);

    ~UserInterface() override;

private:
    // The screens at the bottom of the stack, in the order that dragging down reveals them. The
    // last one reveals the first. Every second one is white, to tell them apart when dragged
    enum class HomeScreen : uint8_t
    {
        kClock,
        kCalendar,
        kGps,
        kMenu,

        kCount,
    };

    // LVGL renders this many full rows at a time
    static constexpr auto kDrawBufferRows = 16;
    // The oldest are dropped beyond this, since RAM is limited
    static constexpr auto kMaxMessages = 8;
    // The display is readable without it, so only lit briefly on activity
    static constexpr uint8_t kBacklightPercent = 100;
    static constexpr auto kBacklightTimeout = 5s;
    // For updates, unless it's charging
    static constexpr uint8_t kMinUpdateSoc = 30;
    // From when the screen is locked, i.e., in addition to the lock timeout
    static constexpr auto kReturnToClockTimeout = 10s;
    // Between the frames of a slide, in addition to drawing them
    static constexpr milliseconds kSlideFrameDelay = 5ms;

    void OnStartup() final;
    std::optional<milliseconds> OnActivation() final;

    void HandleInput(const hal::IInput::Event& event);

    // A new message, or an update of one with the same ID
    void AddMessage(const MSG::message& message);
    void RemoveMessage(uint32_t id);
    // The version etc., as a message
    void ShowInfo();

    void ShowIncomingCall(const MSG::incoming_call& call);
    // Answered or ended, here or on the phone
    void HideIncomingCall();

    void ShowNightScreen(bool standby_mode);

    // Accept a firmware update, if there's enough battery for it. Closed when it's no longer
    // accepted
    void ShowUpdateScreen();

    std::unique_ptr<IScreen> CreateHomeScreen(HomeScreen home, lv_display_t* display);
    // The one revealed behind the current home screen
    HomeScreen GetNextHome() const;
    // If the clock replaces it after a while without input
    static bool ReturnsToClock(HomeScreen home);

    // Returns true if the event was part of a drag, i.e., not for the screens
    bool HandleDrag(const hal::IInput::Event& event);
    void CancelDrag();
    // Animate the released screen to the top or bottom, see StepSlide()
    void StartSlide(ScreenSlide::Direction direction, uint16_t offset);
    void StepSlide();
    // Skip the rest of the animation, if any
    void FinishSlide();
    // The next home screen, replacing the current back screen
    void CreateBackScreen();
    // Slide the front screen, which reveals the back screen
    void SlideTo(uint16_t offset);
    // Replace the home screen, also if there are others on top of it, and cover the back again
    void SwitchHomeScreen(HomeScreen home);

    SlidingDisplay m_sliding_display;
    hal::IDisplayBrightness& m_backlight;
    ApplicationState& m_state;
    PostOffice<MSG::AllMessages>& m_post_office;
    hal::IOtaUpdater& m_ota_updater;
    std::span<const DebugHistogram> m_histograms;

    std::unique_ptr<Mailbox<MSG::AllMessages>> m_mailbox;
    ApplicationState::PartialReadOnlyCache<AS::screen_locked, AS::standby_mode> m_state_cache;

    lv_display_t* m_front_lvgl_display {nullptr};
    // Drawn also while covered by the front, see SlidingDisplay
    lv_display_t* m_back_lvgl_display {nullptr};
    // Shared, since the LVGL displays are rendered one at a time and the flush is synchronous. LVGL
    // rejects unaligned buffers
    alignas(LV_DRAW_BUF_ALIGN)
        std::array<uint16_t, hal::GetDisplayExtents().width * kDrawBufferRows> m_draw_buffer {};

    ListenerCookie m_state_listener;
    os::TimerHandle m_backlight_timer;
    // Only while locked
    os::TimerHandle m_return_to_clock_timer;

    ScreenStack m_screen_stack;
    std::unique_ptr<Indicators> m_indicators;
    HomeScreen m_home {HomeScreen::kClock};
    // The bottom of the screen stack
    std::unique_ptr<IScreen> m_home_screen;
    std::unique_ptr<MessageScreen> m_message_screen;
    std::unique_ptr<IncomingCallScreen> m_incoming_call_screen;
    std::unique_ptr<NightScreen> m_night_screen;
    std::unique_ptr<SettingsScreen> m_settings_screen;
    std::unique_ptr<UpdateScreen> m_update_screen;
    std::unique_ptr<WorkoutModeScreen> m_workout_mode_screen;

    ScreenDragger m_screen_dragger;
    // Only after a released drag, until the screen is at the top or bottom
    std::optional<ScreenSlide> m_slide;
    // The next home screen, revealed behind the current one when it's dragged down. Always there,
    // but only updated while revealed. Recreated on the front display when selected, since LVGL
    // screens can't move to another display
    std::unique_ptr<IScreen> m_back_screen;

    // Oldest first
    std::vector<MSG::message> m_messages;
};
