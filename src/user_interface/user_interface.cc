#include "user_interface.hh"

#include "debug_assert.hh"
#include "indicators.hh"
#include "screens/clock_screen.hh"
#include "screens/incoming_call_screen.hh"
#include "screens/message_screen.hh"
#include "screens/night_screen.hh"

#include <algorithm>

UserInterface::UserInterface(hal::IRowDisplay& display,
                             hal::IDisplayBrightness& backlight,
                             hal::IInput& input,
                             ApplicationState& state,
                             PostOffice<MSG::AllMessages>& post_office)
    : m_display(display)
    , m_backlight(backlight)
    , m_input(input)
    , m_state(state)
    , m_post_office(post_office)
    , m_mailbox(m_post_office.Subscribe<MSG::incoming_call,
                                        MSG::call_ended,
                                        MSG::call_started,
                                        MSG::dismiss_message,
                                        MSG::message>(GetNotifier()))
    , m_state_cache(m_state)
{
    // The clock separately, since it's detached in night mode
    m_clock_listener = m_state.AttachListener<AS::clock>(GetNotifier());
    m_state_listener = m_state.AttachListener<AS::timezone,
                                              AS::weather,
                                              AS::calendar,
                                              AS::screen_locked,
                                              AS::night_mode,
                                              AS::bluetooth::connected,
                                              AS::call_ongoing,
                                              AS::debugger_attached>(GetNotifier());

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
    m_state_cache.Pull();

    debug_assert(m_lvgl_display == nullptr);

    lv_init();
    lv_tick_set_cb(os::GetTimeStampRaw);

    SetupLvglDisplay();

    m_indicators = std::make_unique<Indicators>(m_state);
    m_clock_screen = std::make_unique<ClockScreen>(m_screen_stack, m_state);
    m_message_screen = std::make_unique<MessageScreen>(
        m_screen_stack, GetTimerManager(), m_state, [this](uint32_t id) {
            m_post_office.Send<MSG::user_dismissed_message>({id});
            RemoveMessage(id);
        });
    m_incoming_call_screen = std::make_unique<IncomingCallScreen>(m_screen_stack);
    m_night_screen = std::make_unique<NightScreen>(m_screen_stack);

    m_screen_stack.Push(*m_clock_screen);
}

void
UserInterface::AddMessage(const MSG::message& message)
{
    auto it = std::ranges::find(m_messages, message.id, &MSG::message::id);

    if (it != m_messages.end())
    {
        *it = message;
    }
    else
    {
        if (m_messages.size() == kMaxMessages)
        {
            m_messages.erase(m_messages.begin());
        }
        m_messages.push_back(message);
    }

    m_message_screen->SetMessages(m_messages);
    // The call has priority. The message is shown after it instead
    if (&m_screen_stack.Top() != m_message_screen.get() &&
        &m_screen_stack.Top() != m_incoming_call_screen.get())
    {
        // Shown on top of all screens for now. Later, some might show an icon instead
        m_screen_stack.Push(*m_message_screen);
    }
}

void
UserInterface::RemoveMessage(uint32_t id)
{
    auto it = std::ranges::find(m_messages, id, &MSG::message::id);

    if (it == m_messages.end())
    {
        return;
    }

    m_messages.erase(it);
    m_message_screen->SetMessages(m_messages);

    if (m_messages.empty() && &m_screen_stack.Top() == m_message_screen.get())
    {
        m_screen_stack.Pop();
    }
}

void
UserInterface::ShowIncomingCall(const MSG::incoming_call& call)
{
    m_incoming_call_screen->SetCaller(call);
    // On top of all screens. Does nothing if already shown, e.g., on a repeated notification
    m_screen_stack.Push(*m_incoming_call_screen);
}

void
UserInterface::HideIncomingCall()
{
    if (&m_screen_stack.Top() != m_incoming_call_screen.get())
    {
        return;
    }

    m_screen_stack.Pop();

    // Messages that arrived during the call. Or, if they were all dismissed during it, leave the
    // empty message screen that was under the call
    if (!m_messages.empty())
    {
        m_screen_stack.Push(*m_message_screen);
    }
    else if (&m_screen_stack.Top() == m_message_screen.get())
    {
        m_screen_stack.Pop();
    }
}

void
UserInterface::ShowNightScreen(bool night_mode)
{
    if (night_mode)
    {
        // On top of all screens. Bluetooth is off in night mode, so nothing is pushed on top
        m_screen_stack.Push(*m_night_screen);
        // The night screen has no time, so don't wake up every minute
        m_clock_listener.Reset();
    }
    else
    {
        // The screen below gets the current time in Update() in this activation
        m_clock_listener = m_state.AttachListener<AS::clock>(GetNotifier());

        if (&m_screen_stack.Top() == m_night_screen.get())
        {
            m_screen_stack.Pop();
        }
    }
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
    m_mailbox->Collect()
        .On<MSG::message>([this](auto message) { AddMessage(*message); })
        .On<MSG::dismiss_message>([this](auto dismiss) { RemoveMessage(dismiss->id); })
        .On<MSG::incoming_call>([this](auto call) { ShowIncomingCall(*call); })
        .On<MSG::call_started>([this]() { HideIncomingCall(); })
        .On<MSG::call_ended>([this]() { HideIncomingCall(); });

    hal::IInput::Event event;

    m_state_cache.Pull()
        .OnNewValue<AS::screen_locked>([this](auto locked) {
            if (!locked)
            {
                StartInputTimer();
            }
        })
        .OnNewValue<AS::night_mode>([this](auto night_mode) { ShowNightScreen(night_mode); });

    while (m_input_queue.pop(event))
    {
        if (event.type == hal::IInput::EventType::kButtonDown)
        {
            // Temporary: Should be handled some other way
            m_backlight.SetBrightness(100);
            m_backlight_timer = StartTimer(5s, [this]() {
                m_backlight.SetBrightness(0);

                return std::nullopt;
            });
        }
        m_screen_stack.Top().HandleInput(event);

        StartInputTimer();
    }

    auto screen_wakeup = m_screen_stack.Top().Update();
    m_indicators->Update();

    // Render the changes now, since the thread might sleep past the LVGL refresh period
    lv_refr_now(m_lvgl_display);
    auto lvgl_delay = lv_timer_handler();

    if (lvgl_delay != LV_NO_TIMER_READY &&
        (lv_display_get_screen_loading(m_lvgl_display) || lv_anim_count_running() > 0 ||
         lv_display_get_inactive_time(m_lvgl_display) < 500))
    {
        return os::SelectWakeup(screen_wakeup, std::optional(milliseconds(lvgl_delay)));
    }

    // Otherwise sleep until the screen wants an update, or an event arrives
    return screen_wakeup;
}


void
UserInterface::StartInputTimer()
{
    m_lock_timer = StartTimer(5s, [this]() {
        m_state.Set<AS::screen_locked>(true);

        return std::nullopt;
    });
}