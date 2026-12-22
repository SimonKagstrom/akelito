#pragma once

#include "application_state.hh"
#include "base_thread.hh"
#include "debug_histogram.hh"
#include "hal/i_display_brightness.hh"
#include "hal/i_input.hh"
#include "hal/i_row_display.hh"
#include "i_display_properties.hh"
#include "messages.hh"
#include "post_office.hh"
#include "screen_dragger.hh"
#include "screen_stack.hh"
#include "sliding_display.hh"

#include <array>
#include <etl/queue_spsc_atomic.h>
#include <lvgl.h>
#include <memory>
#include <span>
#include <vector>

class CalendarScreen;
class IncomingCallScreen;
class Indicators;
class MessageScreen;
class NightScreen;

class UserInterface : public os::BaseThread
{
public:
    /// @param histograms shown with the button on the clock screen. Must outlive this
    UserInterface(hal::IRowDisplay& display,
                  hal::IDisplayBrightness& backlight,
                  hal::IInput& input,
                  ApplicationState& state,
                  PostOffice<MSG::AllMessages>& post_office,
                  std::span<const DebugHistogram> histograms);

    ~UserInterface() override;

private:
    // The screens at the bottom of the stack, in the order that dragging down reveals them. The
    // last one reveals the first
    enum class HomeScreen : uint8_t
    {
        kClock,
        kCalendar,

        kCount,
    };

    // LVGL renders this many full rows at a time
    static constexpr auto kDrawBufferRows = 16;
    // The oldest are dropped beyond this, since RAM is limited
    static constexpr auto kMaxMessages = 8;
    // The display is readable without it, so only lit briefly on activity
    static constexpr uint8_t kBacklightPercent = 100;
    static constexpr auto kBacklightTimeout = 5s;
    static constexpr auto kInputQueueSize = 16;
    // Not used by touch moves, to never lose the others
    static constexpr auto kReservedInputEvents = 4;

    void OnStartup() final;
    std::optional<milliseconds> OnActivation() final;

    // A new message, or an update of one with the same ID
    void AddMessage(const MSG::message& message);
    void RemoveMessage(uint32_t id);

    void ShowIncomingCall(const MSG::incoming_call& call);
    // Answered or ended, here or on the phone
    void HideIncomingCall();

    void ShowNightScreen(bool night_mode);

    std::unique_ptr<IScreen> CreateHomeScreen(HomeScreen home, lv_display_t* display);
    // The one revealed behind the current home screen
    HomeScreen GetNextHome() const;

    // Returns true if the event was part of a drag, i.e., not for the screens
    bool HandleDrag(const hal::IInput::Event& event);
    void CancelDrag();
    // The next home screen, replacing the current back screen
    void CreateBackScreen();
    // Slide the front screen, which reveals the back screen
    void SlideTo(uint16_t offset);
    // Make the revealed screen the home screen, and cover the back again
    void SwitchHomeScreen();

    SlidingDisplay m_sliding_display;
    hal::IDisplayBrightness& m_backlight;
    hal::IInput& m_input;
    ApplicationState& m_state;
    PostOffice<MSG::AllMessages>& m_post_office;
    std::span<const DebugHistogram> m_histograms;

    std::unique_ptr<Mailbox<MSG::AllMessages>> m_mailbox;
    ApplicationState::PartialReadOnlyCache<AS::screen_locked, AS::night_mode> m_state_cache;

    lv_display_t* m_front_lvgl_display {nullptr};
    // Drawn also while covered by the front, see SlidingDisplay
    lv_display_t* m_back_lvgl_display {nullptr};
    // Shared, since the LVGL displays are rendered one at a time and the flush is synchronous. LVGL
    // rejects unaligned buffers
    alignas(LV_DRAW_BUF_ALIGN)
        std::array<uint16_t, hal::kDisplayWidth * kDrawBufferRows> m_draw_buffer {};

    etl::queue_spsc_atomic<hal::IInput::Event, kInputQueueSize> m_input_queue;
    ListenerCookie m_input_listener;
    ListenerCookie m_state_listener;
    os::TimerHandle m_backlight_timer;

    ScreenStack m_screen_stack;
    std::unique_ptr<Indicators> m_indicators;
    HomeScreen m_home {HomeScreen::kClock};
    // The bottom of the screen stack
    std::unique_ptr<IScreen> m_home_screen;
    std::unique_ptr<MessageScreen> m_message_screen;
    std::unique_ptr<IncomingCallScreen> m_incoming_call_screen;
    std::unique_ptr<NightScreen> m_night_screen;

    ScreenDragger m_screen_dragger;
    // The next home screen, revealed behind the current one when it's dragged down. Always there,
    // but only updated while revealed. Recreated on the front display when selected, since LVGL
    // screens can't move to another display
    std::unique_ptr<IScreen> m_back_screen;

    // Oldest first
    std::vector<MSG::message> m_messages;
};
