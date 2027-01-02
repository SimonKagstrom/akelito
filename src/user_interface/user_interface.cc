#include "user_interface.hh"

#include "debug_assert.hh"
#include "indicators.hh"
#include "screens/calendar_screen.hh"
#include "screens/clock_screen.hh"
#include "screens/gps_screen.hh"
#include "screens/incoming_call_screen.hh"
#include "screens/menu_screen.hh"
#include "screens/message_screen.hh"
#include "screens/night_screen.hh"
#include "screens/settings_screen.hh"
#include "screens/update_screen.hh"
#include "screens/workout_mode_screen.hh"
#include "time_string.hh"
#include "ui_display.hh"

#include <algorithm>
#include <fmt/format.h>
#include <utility>

namespace
{

// The most negative ID for Gadgetbridge, so unlikely to be used by the phone
constexpr uint32_t kInfoMessageId = 0x80000000;

} // namespace

UserInterface::UserInterface(hal::IRowDisplay& display,
                             hal::IDisplayBrightness& backlight,
                             ApplicationState& state,
                             PostOffice<MSG::AllMessages>& post_office,
                             hal::IOtaUpdater& ota_updater,
                             std::span<const DebugHistogram> histograms)
    : m_sliding_display(display)
    , m_backlight(backlight)
    , m_state(state)
    , m_post_office(post_office)
    , m_ota_updater(ota_updater)
    , m_histograms(histograms)
    , m_mailbox(m_post_office.Subscribe<MSG::incoming_call,
                                        MSG::call_ended,
                                        MSG::call_started,
                                        MSG::dismiss_message,
                                        MSG::message,
                                        MSG::input_event>(GetNotifier()))
    , m_state_cache(m_state)
{
    // The clock doesn't tick in standby mode, so this doesn't wake the night screen. During workouts,
    // the time wakes this once a second, and the track etc. are updated along with it
    m_state_listener = m_state.AttachListener<AS::clock,
                                              AS::timezone,
                                              AS::weather,
                                              AS::calendar,
                                              AS::screen_locked,
                                              AS::screen_touch_unlock_armed,
                                              AS::standby_mode,
                                              AS::bluetooth::connected,
                                              AS::call_ongoing,
                                              AS::debugger_attached,
                                              AS::gps::enabled,
                                              AS::gps::status,
                                              AS::navigation,
                                              AS::ota::active,
                                              AS::ota::application_updated,
                                              AS::ota::progress,
                                              AS::workout::distance,
                                              AS::workout::time>(GetNotifier());
}

UserInterface::~UserInterface() = default;

void
UserInterface::OnStartup()
{
    m_state_cache.Pull();

    debug_assert(m_front_lvgl_display == nullptr);

    lv_init();
    lv_tick_set_cb(os::GetTimeStampRaw);

    // Flipped when both displays have been rendered, see OnActivation()
    m_front_lvgl_display = ui::CreateRowDisplay(m_sliding_display.GetFront(), m_draw_buffer);
    m_back_lvgl_display = ui::CreateRowDisplay(m_sliding_display.GetBack(), m_draw_buffer);

    m_indicators = std::make_unique<Indicators>(m_front_lvgl_display, m_state);
    m_home_screen = CreateHomeScreen(m_home, m_front_lvgl_display);
    m_message_screen = std::make_unique<MessageScreen>(
        m_front_lvgl_display, m_screen_stack, GetTimerManager(), m_state, [this](uint32_t id) {
            // The phone doesn't know about the info
            if (id != kInfoMessageId)
            {
                m_post_office.Send<MSG::user_dismissed_message>({id});
            }
            RemoveMessage(id);
        });
    m_incoming_call_screen =
        std::make_unique<IncomingCallScreen>(m_front_lvgl_display, m_screen_stack);
    m_night_screen = std::make_unique<NightScreen>(m_front_lvgl_display, m_screen_stack);
    m_settings_screen = std::make_unique<SettingsScreen>(
        m_front_lvgl_display, m_screen_stack, GetTimerManager(), m_state);
    m_update_screen = std::make_unique<UpdateScreen>(
        m_front_lvgl_display, m_screen_stack, GetTimerManager(), m_state, m_ota_updater);
    m_workout_mode_screen = std::make_unique<WorkoutModeScreen>(
        m_front_lvgl_display, m_screen_stack, GetTimerManager(), m_state);

    m_screen_stack.Push(*m_home_screen);
    CreateBackScreen();
}

std::unique_ptr<IScreen>
UserInterface::CreateHomeScreen(HomeScreen home, lv_display_t* display)
{
    switch (home)
    {
    case HomeScreen::kClock:
        return std::make_unique<ClockScreen>(display, m_screen_stack, m_state, m_histograms);
    case HomeScreen::kCalendar:
        return std::make_unique<CalendarScreen>(display, m_screen_stack, m_state);
    case HomeScreen::kGps:
        return std::make_unique<GpsScreen>(
            display, m_screen_stack, GetTimerManager(), m_state, [this]() {
                m_screen_stack.Push(*m_workout_mode_screen);
            });
    case HomeScreen::kMenu:
        return std::make_unique<MenuScreen>(
            display,
            m_screen_stack,
            m_state,
            [this]() { ShowInfo(); },
            [this]() { m_screen_stack.Push(*m_settings_screen); },
            [this]() { m_post_office.Send<MSG::find_phone>({}); },
            [this]() { ShowUpdateScreen(); });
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

bool
UserInterface::ReturnsToClock(HomeScreen home)
{
    return home == HomeScreen::kCalendar || home == HomeScreen::kMenu;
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
UserInterface::ShowInfo()
{
    // Not sent via the post office, since it would vibrate
    AddMessage({.id = kInfoMessageId,
                .source = "Akelito",
                .title = fmt::format("Akelito {}", *m_state.Get<AS::software_version>()),
                .body = fmt::format(
                    "By Simon Kågström\n"
                    "\n"
                    "Battery is at {}%\n"
                    "Uptime is {}\n",
                    m_state.Get<AS::battery::soc>(),
                    SecondsToUptime(m_state.Get<AS::uptime>()))});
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
UserInterface::ShowNightScreen(bool standby_mode)
{
    if (standby_mode)
    {
        // On top of all screens. Bluetooth is off in standby mode, so nothing is pushed on top
        m_screen_stack.Push(*m_night_screen);
    }
    else if (&m_screen_stack.Top() == m_night_screen.get())
    {
        m_screen_stack.Pop();
    }
}

void
UserInterface::ShowUpdateScreen()
{
    if (m_state.Get<AS::battery::soc>() < kMinUpdateSoc && !m_state.Get<AS::battery::charging>())
    {
        AddMessage({.id = kInfoMessageId,
                    .source = "Akelito",
                    .title = "Low battery",
                    .body = "Charge the watch before updating it"});
        return;
    }

    m_state.Set<AS::ota::active>(true);
    m_screen_stack.Push(*m_update_screen);
}

void
UserInterface::HandleInput(const hal::IInput::Event& event)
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

    // The event is for the screen which is slid to
    FinishSlide();
    if (!HandleDrag(event))
    {
        m_screen_stack.Top().HandleInput(event);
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
        StartSlide(ScreenSlide::Direction::kUp, drag->offset);
        break;
    case ScreenDragger::State::kReleasedToBottom:
        StartSlide(ScreenSlide::Direction::kDown, drag->offset);
        break;
    }

    return true;
}

void
UserInterface::CancelDrag()
{
    m_screen_dragger.Cancel();
    FinishSlide();
    SlideTo(0);
}

void
UserInterface::StartSlide(ScreenSlide::Direction direction, uint16_t offset)
{
    m_slide.emplace(direction, offset, os::GetTimeStampRaw());
}

void
UserInterface::StepSlide()
{
    if (!m_slide)
    {
        return;
    }

    const auto now = os::GetTimeStampRaw();
    if (m_slide->IsDone(now))
    {
        FinishSlide();
    }
    else
    {
        SlideTo(m_slide->GetOffset(now));
    }
}

void
UserInterface::FinishSlide()
{
    const auto slide = std::exchange(m_slide, std::nullopt);
    if (!slide)
    {
        return;
    }

    if (slide->GetDirection() == ScreenSlide::Direction::kDown)
    {
        SwitchHomeScreen(GetNextHome());
    }
    else
    {
        SlideTo(0);
    }
}

void
UserInterface::CreateBackScreen()
{
    if (m_back_screen)
    {
        m_back_screen->Deactivate();
    }

    // Loaded before the old one is deleted, which is then no longer the active screen
    auto back = CreateHomeScreen(GetNextHome(), m_back_lvgl_display);
    back->Activate();
    // Drawn on the next refresh
    (void)back->Update();
    m_back_screen = std::move(back);
}

void
UserInterface::SlideTo(uint16_t offset)
{
    if (m_sliding_display.GetOffset() == 0 && offset > 0)
    {
        // Not updated while hidden, so catch up. Drawn before its rows are shown
        (void)m_back_screen->Update();
        lv_refr_now(m_back_lvgl_display);
    }

    const auto rows = m_sliding_display.SetOffset(offset);
    ui::InvalidateRows(m_front_lvgl_display, rows.y, rows.height);
}

void
UserInterface::SwitchHomeScreen(HomeScreen home)
{
    // The others (messages, calls etc.) are on the front display, so a revealed screen is
    // recreated there. Loading it redraws all of the front
    m_home = home;
    auto screen = CreateHomeScreen(m_home, m_front_lvgl_display);
    m_screen_stack.ReplaceHome(*screen);
    m_home_screen = std::move(screen);

    SlideTo(0);

    // The one after it is revealed next
    CreateBackScreen();
}

std::optional<milliseconds>
UserInterface::OnActivation()
{
    m_mailbox->Collect()
        .On<MSG::message>([this](const MSG::message& message) { AddMessage(message); })
        .On<MSG::dismiss_message>(
            [this](const MSG::dismiss_message& dismiss) { RemoveMessage(dismiss.id); })
        .On<MSG::incoming_call>([this](const MSG::incoming_call& call) { ShowIncomingCall(call); })
        .On<MSG::call_started>([this]() { HideIncomingCall(); })
        .On<MSG::call_ended>([this]() { HideIncomingCall(); })
        .On<MSG::input_event>([this](const MSG::input_event& input) { HandleInput(input.event); });

    m_state_cache.Pull()
        .OnNewValue<AS::screen_locked>([this](auto locked) {
            if (locked)
            {
                // There are no more touch events
                CancelDrag();

                if (ReturnsToClock(m_home))
                {
                    m_return_to_clock_timer = StartTimer(kReturnToClockTimeout, [this]() {
                        SwitchHomeScreen(HomeScreen::kClock);

                        return std::nullopt;
                    });
                }
            }
            else
            {
                m_return_to_clock_timer = nullptr;
                // Update back screen contents when the screen is unlocked (prepare for sliding)
                m_back_screen->Update();
            }
        })
        .OnNewValue<AS::standby_mode>([this](auto standby_mode) { ShowNightScreen(standby_mode); });

    // A message, call etc. has been shown on top of the dragged or sliding screen
    if ((m_screen_dragger.IsDragging() || m_slide) && m_screen_stack.Depth() != 1)
    {
        CancelDrag();
    }
    StepSlide();

    // Dismissed or timed out, possibly while there was something on top of it
    if (&m_screen_stack.Top() == m_update_screen.get() && !m_state.Get<AS::ota::active>())
    {
        m_screen_stack.Pop();
    }

    auto screen_wakeup = m_screen_stack.Top().Update();
    // Only kept up to date while revealed
    if (m_sliding_display.GetOffset() > 0)
    {
        screen_wakeup = os::SelectWakeup(screen_wakeup, m_back_screen->Update());
    }
    m_indicators->Update();

    // Render the changes now, since the thread might sleep past the LVGL refresh period
    lv_refr_now(m_front_lvgl_display);
    lv_refr_now(m_back_lvgl_display);
    auto lvgl_delay = lv_timer_handler();
    m_sliding_display.Flip();

    if (m_slide)
    {
        screen_wakeup = os::SelectWakeup(screen_wakeup, std::optional(kSlideFrameDelay));
    }

    if (lvgl_delay != LV_NO_TIMER_READY &&
        (lv_display_get_screen_loading(m_front_lvgl_display) || lv_anim_count_running() > 0 ||
         lv_display_get_inactive_time(m_front_lvgl_display) < 500))
    {
        return os::SelectWakeup(screen_wakeup, std::optional(milliseconds(lvgl_delay)));
    }

    // Otherwise sleep until the screen wants an update, or an event arrives
    return screen_wakeup;
}
