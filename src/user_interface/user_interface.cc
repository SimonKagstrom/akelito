#include "user_interface.hh"

#include "debug_assert.hh"
#include "indicators.hh"
#include "screens/calendar_screen.hh"
#include "screens/clock_screen.hh"
#include "screens/incoming_call_screen.hh"
#include "screens/message_screen.hh"
#include "screens/night_screen.hh"
#include "ui_display.hh"

#include <algorithm>

UserInterface::UserInterface(hal::IRowDisplay& display,
                             hal::IDisplayBrightness& backlight,
                             hal::IInput& input,
                             ApplicationState& state,
                             PostOffice<MSG::AllMessages>& post_office)
    : m_sliding_display(display)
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
    // The clock doesn't tick in night mode, so this doesn't wake the night screen
    m_state_listener = m_state.AttachListener<AS::clock,
                                              AS::timezone,
                                              AS::weather,
                                              AS::calendar,
                                              AS::screen_locked,
                                              AS::night_mode,
                                              AS::bluetooth::connected,
                                              AS::call_ongoing,
                                              AS::debugger_attached>(GetNotifier());

    // Context: Interrupt/another thread
    m_input_listener = m_input.AttachListener([this](auto event) {
        // Moves come often, and the next one (or the touch up) has the new position anyway
        if (event.type != hal::IInput::EventType::kTouchMove ||
            m_input_queue.available() > kReservedInputEvents)
        {
            m_input_queue.push(event);
        }
        Awake();
    });
}

UserInterface::~UserInterface() = default;

void
UserInterface::OnStartup()
{
    m_state_cache.Pull();

    debug_assert(m_front_lvgl_display == nullptr);

    lv_init();
    lv_tick_set_cb(os::GetTimeStampRaw);

    m_front_lvgl_display = CreateLvglDisplay(m_sliding_display.GetFront());
    m_back_lvgl_display = CreateLvglDisplay(m_sliding_display.GetBack());
    ui::SetRedrawEnabled(m_back_lvgl_display, false);

    m_indicators = std::make_unique<Indicators>(m_front_lvgl_display, m_state);
    m_home_screen = CreateHomeScreen(m_home, m_front_lvgl_display);
    m_message_screen = std::make_unique<MessageScreen>(
        m_front_lvgl_display, m_screen_stack, GetTimerManager(), m_state, [this](uint32_t id) {
            m_post_office.Send<MSG::user_dismissed_message>({id});
            RemoveMessage(id);
        });
    m_incoming_call_screen =
        std::make_unique<IncomingCallScreen>(m_front_lvgl_display, m_screen_stack);
    m_night_screen = std::make_unique<NightScreen>(m_front_lvgl_display, m_screen_stack);

    m_screen_stack.Push(*m_home_screen);
}

std::unique_ptr<IScreen>
UserInterface::CreateHomeScreen(HomeScreen home, lv_display_t* display)
{
    switch (home)
    {
    case HomeScreen::kClock:
        return std::make_unique<ClockScreen>(display, m_screen_stack, m_state);
    case HomeScreen::kCalendar:
        return std::make_unique<CalendarScreen>(display, m_screen_stack, m_state);
    case HomeScreen::kCount:
        break;
    }

    debug_assert(false);
    return nullptr;
}

UserInterface::HomeScreen
UserInterface::GetNextHome() const
{
    constexpr auto kCount = static_cast<uint8_t>(HomeScreen::kCount);

    return static_cast<HomeScreen>((static_cast<uint8_t>(m_home) + 1) % kCount);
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
    }
    else if (&m_screen_stack.Top() == m_night_screen.get())
    {
        m_screen_stack.Pop();
    }
}

bool
UserInterface::HandleDrag(const hal::IInput::Event& event)
{
    // Only the home screen can be dragged
    if (m_screen_stack.Depth() != 1)
    {
        return false;
    }

    const auto drag = m_screen_dragger.OnInput(event);
    if (!drag)
    {
        return false;
    }

    switch (drag->state)
    {
    case ScreenDragger::State::kDragging:
        SlideTo(drag->offset);
        break;
    case ScreenDragger::State::kReleasedToTop:
        SlideTo(0);
        break;
    case ScreenDragger::State::kReleasedToBottom:
        SwitchHomeScreen();
        break;
    }

    return true;
}

void
UserInterface::CancelDrag()
{
    m_screen_dragger.Cancel();
    SlideTo(0);
}

void
UserInterface::SlideTo(uint16_t offset)
{
    if (offset > 0 && !m_back_screen)
    {
        m_back_screen = CreateHomeScreen(GetNextHome(), m_back_lvgl_display);
        // Before enabling redraws, since only the revealed rows are needed
        m_back_screen->Activate();
        ui::SetRedrawEnabled(m_back_lvgl_display, true);
    }

    const auto rows = m_sliding_display.SetOffset(offset);
    ui::InvalidateRows(m_front_lvgl_display, rows.front.y, rows.front.height);
    ui::InvalidateRows(m_back_lvgl_display, rows.back.y, rows.back.height);

    if (offset == 0 && m_back_screen)
    {
        ui::SetRedrawEnabled(m_back_lvgl_display, false);
        m_back_screen->Deactivate();
        m_back_screen = nullptr;
    }
}

void
UserInterface::SwitchHomeScreen()
{
    // Fully reveal the back first, so that the old front is dropped instead of moved. The back
    // isn't redrawn, since it's covered by the same screen right away
    (void)m_sliding_display.SetOffset(hal::kDisplayHeight);

    // The others (messages, calls etc.) are on the front display, so the revealed screen is
    // recreated there. It draws the same rows as the back did, so those aren't sent again
    m_home = GetNextHome();
    auto home = CreateHomeScreen(m_home, m_front_lvgl_display);
    m_screen_stack.ReplaceHome(*home);
    m_home_screen = std::move(home);

    // Redraws all of the front, and drops the back screen
    SlideTo(0);
}

lv_display_t*
UserInterface::CreateLvglDisplay(hal::IRowDisplay& display)
{
    auto lvgl_display = lv_display_create(hal::kDisplayWidth, hal::kDisplayHeight);

    lv_display_set_user_data(lvgl_display, &display);
    lv_display_set_buffers(lvgl_display,
                           m_draw_buffer.data(),
                           nullptr,
                           sizeof(m_draw_buffer),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);

    // The display is written in full rows, so widen all invalidated areas
    lv_display_add_event_cb(
        lvgl_display,
        [](lv_event_t* e) {
            auto area = lv_event_get_invalidated_area(e);

            area->x1 = 0;
            area->x2 = hal::kDisplayWidth - 1;
        },
        LV_EVENT_INVALIDATE_AREA,
        nullptr);

    // Flipped when both displays have been rendered, see OnActivation()
    lv_display_set_flush_cb(
        lvgl_display, [](lv_display_t* lvgl_display, const lv_area_t* area, uint8_t* px_map) {
            auto p = static_cast<hal::IRowDisplay*>(lv_display_get_user_data(lvgl_display));

            p->WriteRgb565Rows(
                area->y1, lv_area_get_height(area), reinterpret_cast<const uint16_t*>(px_map));
            lv_display_flush_ready(lvgl_display);
        });

    return lvgl_display;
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
            if (locked)
            {
                // There are no more touch events
                CancelDrag();
            }
            else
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
        if (!HandleDrag(event))
        {
            m_screen_stack.Top().HandleInput(event);
        }

        StartInputTimer();
    }

    // A message, call etc. has been shown on top of the dragged screen
    if (m_screen_dragger.IsDragging() && m_screen_stack.Depth() != 1)
    {
        CancelDrag();
    }

    auto screen_wakeup = m_screen_stack.Top().Update();
    if (m_back_screen)
    {
        screen_wakeup = os::SelectWakeup(screen_wakeup, m_back_screen->Update());
    }
    m_indicators->Update();

    // Render the changes now, since the thread might sleep past the LVGL refresh period
    lv_refr_now(m_front_lvgl_display);
    if (m_back_screen)
    {
        lv_refr_now(m_back_lvgl_display);
    }
    auto lvgl_delay = lv_timer_handler();
    m_sliding_display.Flip();

    if (lvgl_delay != LV_NO_TIMER_READY &&
        (lv_display_get_screen_loading(m_front_lvgl_display) || lv_anim_count_running() > 0 ||
         lv_display_get_inactive_time(m_front_lvgl_display) < 500))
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