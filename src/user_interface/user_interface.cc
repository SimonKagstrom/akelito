#include "user_interface.hh"

#include "debug_assert.hh"
#include "screens/clock_screen.hh"

UserInterface::UserInterface(hal::IRowDisplay& display,
                             hal::IInput& input,
                             ApplicationState& state,
                             PostOffice<MSG::AllMessages>& post_office)
    : m_display(display)
    , m_input(input)
    , m_state(state)
    , m_post_office(post_office)
{
    m_state_listener = m_state.AttachListener<AS::clock, AS::timezone>(GetNotifier());

    // Context: Interrupt/another thread
    m_input_listener = m_input.AttachListener([this](auto event) {
        m_input_queue.push(event);
        Awake();
    });
}

UserInterface::~UserInterface() = default;

void
UserInterface::OnStartup()
{
    debug_assert(m_lvgl_display == nullptr);

    lv_init();
    lv_tick_set_cb(os::GetTimeStampRaw);

    SetupLvglDisplay();

    m_clock_screen = std::make_unique<ClockScreen>(m_screen_stack, m_state);
    m_screen_stack.Push(*m_clock_screen);
}

void
UserInterface::SetupLvglDisplay()
{
    m_lvgl_display = lv_display_create(hal::kDisplayWidth, hal::kDisplayHeight);
    lv_display_set_user_data(m_lvgl_display, this);
    lv_display_set_buffers(m_lvgl_display,
                           m_draw_buffer.data(),
                           nullptr,
                           sizeof(m_draw_buffer),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);

    // The display is written in full rows, so widen all invalidated areas
    lv_display_add_event_cb(
        m_lvgl_display,
        [](lv_event_t* e) {
            auto area = lv_event_get_invalidated_area(e);

            area->x1 = 0;
            area->x2 = hal::kDisplayWidth - 1;
        },
        LV_EVENT_INVALIDATE_AREA,
        nullptr);

    lv_display_set_flush_cb(
        m_lvgl_display, [](lv_display_t* display, const lv_area_t* area, uint8_t* px_map) {
            auto p = static_cast<UserInterface*>(lv_display_get_user_data(display));

            p->m_display.WriteRgb565Rows(
                area->y1, lv_area_get_height(area), reinterpret_cast<const uint16_t*>(px_map));
            if (lv_display_flush_is_last(display))
            {
                p->m_display.Flip();
            }
            lv_display_flush_ready(display);
        });
}

std::optional<milliseconds>
UserInterface::OnActivation()
{
    hal::IInput::Event event;

    while (m_input_queue.pop(event))
    {
        m_screen_stack.Top().HandleInput(event);
    }

    auto screen_wakeup = m_screen_stack.Top().Update();

    // Render the changes now, since the thread might sleep past the LVGL refresh period
    lv_refr_now(m_lvgl_display);
    auto lvgl_delay = lv_timer_handler();

    if (lvgl_delay != LV_NO_TIMER_READY && (lv_display_get_screen_loading(m_lvgl_display) ||
                                            // Half a second of activity on input (for animations)
                                            lv_display_get_inactive_time(m_lvgl_display) < 500))
    {
        return os::SelectWakeup(screen_wakeup, std::optional(milliseconds(lvgl_delay)));
    }

    // Otherwise sleep until the screen wants an update, or an event arrives
    return screen_wakeup;
}
