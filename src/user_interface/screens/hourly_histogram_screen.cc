#include "hourly_histogram_screen.hh"

#include "debug_assert.hh"
#include "message_font.h"
#include "ui_colors.hh"
#include "ui_style.hh"

#include <fmt/format.h>
#include <string>

namespace
{

// With the quiet zone, which the QR code includes
constexpr auto kQrCodeSize = 148;

} // namespace

HourlyHistogramScreen::HourlyHistogramScreen(lv_display_t* display,
                                             IScreenNavigator& navigator,
                                             std::span<const DebugHistogram> histograms)
    : ScreenBase(display, navigator)
    , m_histograms(histograms)
{
    debug_assert(!m_histograms.empty());

    ui::StyleScreen(m_screen);

    lv_obj_set_flex_flow(m_screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(
        m_screen, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(m_screen, 4, LV_PART_MAIN);

    // In case the name doesn't fit
    m_status_label = ui::CreateLabel(m_screen, &message_font);
    lv_obj_set_width(m_status_label, lv_pct(100));
    lv_obj_set_style_text_align(m_status_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_long_mode(m_status_label, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
}

void
HourlyHistogramScreen::OnActivation()
{
    // Above the status
    m_qrcode = lv_qrcode_create(m_screen);
    lv_obj_move_to_index(m_qrcode, 0);
    lv_qrcode_set_size(m_qrcode, kQrCodeSize);
    lv_qrcode_set_dark_color(m_qrcode, ui::kBlack);
    lv_qrcode_set_light_color(m_qrcode, ui::kWhite);
    lv_qrcode_set_quiet_zone(m_qrcode, true);

    Show();
}

void
HourlyHistogramScreen::OnDeactivation()
{
    lv_obj_delete(m_qrcode);
    m_qrcode = nullptr;
}

void
HourlyHistogramScreen::Show()
{
    const auto& [name, histogram] = m_histograms[m_index];
    const auto day = histogram.Read();

    // Only the counts, since a longer text needs a denser QR code
    fmt::memory_buffer text;
    for (auto count : day.counts)
    {
        fmt::format_to(std::back_inserter(text), "{}\n", count);
    }
    lv_qrcode_update(m_qrcode, text.data(), text.size());

    lv_label_set_text(m_status_label, std::string(name).c_str());
}

std::optional<milliseconds>
HourlyHistogramScreen::Update()
{
    // A snapshot from when it was shown
    return std::nullopt;
}

void
HourlyHistogramScreen::HandleInput(const hal::IInput::Event& event)
{
    switch (event.type)
    {
    case hal::IInput::EventType::kButtonDown:
        m_navigator.Pop();
        break;
    case hal::IInput::EventType::kTouchUp:
        // Also a new snapshot, with a single histogram
        m_index = (m_index + 1) % m_histograms.size();
        Show();
        break;
    default:
        break;
    }
}
