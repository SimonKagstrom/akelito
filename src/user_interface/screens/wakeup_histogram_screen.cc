#include "wakeup_histogram_screen.hh"

#include "ble_link_counters.hh"
#include "hal/i_wakeup_histogram.hh"
#include "message_font.h"
#include "ui_colors.hh"
#include "ui_style.hh"

#include <fmt/format.h>

namespace
{

// With the quiet zone, which the QR code includes
constexpr auto kQrCodeSize = 148;

} // namespace

WakeupHistogramScreen::WakeupHistogramScreen(lv_display_t* display, IScreenNavigator& navigator)
    : ScreenBase(display, navigator)
{
    ui::StyleScreen(m_screen);

    lv_obj_set_flex_flow(m_screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(
        m_screen, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(m_screen, 4, LV_PART_MAIN);

    m_status_label = ui::CreateLabel(m_screen, &message_font);
}

void
WakeupHistogramScreen::OnActivation()
{
    const auto day = hal::IWakeupHistogram::Instance().Read();

    fmt::memory_buffer text;
    for (auto wakeups : day.wakeups)
    {
        fmt::format_to(std::back_inserter(text), "{}\n", wakeups);
    }

    // Above the status
    m_qrcode = lv_qrcode_create(m_screen);
    lv_obj_move_to_index(m_qrcode, 0);
    lv_qrcode_set_size(m_qrcode, kQrCodeSize);
    lv_qrcode_set_dark_color(m_qrcode, ui::kBlack);
    lv_qrcode_set_light_color(m_qrcode, ui::kWhite);
    lv_qrcode_set_quiet_zone(m_qrcode, true);
    lv_qrcode_update(m_qrcode, text.data(), text.size());

    // Temporary: BLE connects, and disconnects by the lost link, dropped by the phone and others
    // (with the last reason). The wakeups are in the QR code
    auto status = fmt::format("C{} L{} D{} O{}",
                              ble_link_counters::connects.load(),
                              ble_link_counters::lost.load(),
                              ble_link_counters::dropped.load(),
                              ble_link_counters::other.load());
    if (ble_link_counters::other > 0)
    {
        status += fmt::format("({:02x})", ble_link_counters::last_other_reason.load());
    }
    lv_label_set_text(m_status_label, status.c_str());
}

void
WakeupHistogramScreen::OnDeactivation()
{
    lv_obj_delete(m_qrcode);
    m_qrcode = nullptr;
}

std::optional<milliseconds>
WakeupHistogramScreen::Update()
{
    // A snapshot from when it was shown
    return std::nullopt;
}

void
WakeupHistogramScreen::HandleInput(const hal::IInput::Event& event)
{
    if (event.type == hal::IInput::EventType::kButtonDown)
    {
        m_navigator.Pop();
    }
}
