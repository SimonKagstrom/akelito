#pragma once

#include "application_state.hh"
#include "base_thread.hh"
#include "hal/i_display_brightness.hh"
#include "hal/i_input.hh"
#include "hal/i_row_display.hh"
#include "i_display_properties.hh"
#include "messages.hh"
#include "post_office.hh"
#include "screen_stack.hh"
#include "sliding_display.hh"

#include <array>
#include <etl/queue_spsc_atomic.h>
#include <lvgl.h>
#include <memory>
#include <vector>

class ClockScreen;
class IncomingCallScreen;
class Indicators;
class MessageScreen;
class NightScreen;

class UserInterface : public os::BaseThread
{
public:
    UserInterface(hal::IRowDisplay& display,
                  hal::IDisplayBrightness& backlight,
                  hal::IInput& input,
                  ApplicationState& state,
                  PostOffice<MSG::AllMessages>& post_office);

    ~UserInterface() override;

private:
    // LVGL renders this many full rows at a time
    static constexpr auto kDrawBufferRows = 16;
    // The oldest are dropped beyond this, since RAM is limited
    static constexpr auto kMaxMessages = 8;
    // The display is readable without it, so only lit briefly on activity
    static constexpr uint8_t kBacklightPercent = 100;
    static constexpr auto kBacklightTimeout = 5s;

    void OnStartup() final;
    std::optional<milliseconds> OnActivation() final;

    // An LVGL display which draws on the (front or back) display
    lv_display_t* CreateLvglDisplay(hal::IRowDisplay& display);

    // A new message, or an update of one with the same ID
    void AddMessage(const MSG::message& message);
    void RemoveMessage(uint32_t id);

    void ShowIncomingCall(const MSG::incoming_call& call);
    // Answered or ended, here or on the phone
    void HideIncomingCall();

    void ShowNightScreen(bool night_mode);

    void StartInputTimer();

    SlidingDisplay m_sliding_display;
    hal::IDisplayBrightness& m_backlight;
    hal::IInput& m_input;
    ApplicationState& m_state;
    PostOffice<MSG::AllMessages>& m_post_office;

    std::unique_ptr<Mailbox<MSG::AllMessages>> m_mailbox;
    ApplicationState::PartialReadOnlyCache<AS::screen_locked, AS::night_mode> m_state_cache;

    lv_display_t* m_front_lvgl_display {nullptr};
    // Not redrawn while covered by the front
    lv_display_t* m_back_lvgl_display {nullptr};
    // Shared, since the LVGL displays are rendered one at a time and the flush is synchronous. LVGL
    // rejects unaligned buffers
    alignas(LV_DRAW_BUF_ALIGN)
        std::array<uint16_t, hal::kDisplayWidth * kDrawBufferRows> m_draw_buffer {};

    etl::queue_spsc_atomic<hal::IInput::Event, 8> m_input_queue;
    ListenerCookie m_input_listener;
    ListenerCookie m_state_listener;
    os::TimerHandle m_backlight_timer;

    ScreenStack m_screen_stack;
    std::unique_ptr<Indicators> m_indicators;
    std::unique_ptr<ClockScreen> m_clock_screen;
    std::unique_ptr<MessageScreen> m_message_screen;
    std::unique_ptr<IncomingCallScreen> m_incoming_call_screen;
    std::unique_ptr<NightScreen> m_night_screen;

    // Oldest first
    std::vector<MSG::message> m_messages;

    os::TimerHandle m_lock_timer;
};
