#pragma once

#include "application_state.hh"
#include "base_thread.hh"
#include "hal/i_input.hh"
#include "hal/i_row_display.hh"
#include "i_display_properties.hh"
#include "messages.hh"
#include "post_office.hh"
#include "screen_stack.hh"

#include <array>
#include <etl/queue_spsc_atomic.h>
#include <lvgl.h>
#include <memory>

class ClockScreen;

class UserInterface : public os::BaseThread
{
public:
    UserInterface(hal::IRowDisplay& display,
                  hal::IInput& input,
                  ApplicationState& state,
                  PostOffice<MSG::AllMessages>& post_office);

    ~UserInterface() override;

private:
    // LVGL renders this many full rows at a time
    static constexpr auto kDrawBufferRows = 16;

    void OnStartup() final;
    std::optional<milliseconds> OnActivation() final;

    void SetupLvglDisplay();

    hal::IRowDisplay& m_display;
    hal::IInput& m_input;
    ApplicationState& m_state;
    // Not used until messages are shown
    [[maybe_unused]] PostOffice<MSG::AllMessages>& m_post_office;

    lv_display_t* m_lvgl_display {nullptr};
    // LVGL rejects unaligned buffers
    alignas(LV_DRAW_BUF_ALIGN)
        std::array<uint16_t, hal::kDisplayWidth * kDrawBufferRows> m_draw_buffer {};

    etl::queue_spsc_atomic<hal::IInput::Event, 8> m_input_queue;
    ListenerCookie m_input_listener;
    ListenerCookie m_state_listener;

    ScreenStack m_screen_stack;
    std::unique_ptr<ClockScreen> m_clock_screen;
};
