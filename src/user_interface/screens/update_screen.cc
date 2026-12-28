#include "update_screen.hh"

#include "message_font.h"
#include "ui_style.hh"

#include <algorithm>
#include <fmt/format.h>
#include <string_view>

namespace
{

constexpr auto kPadding = 3;

// Shown word by word. The same as in radbuzz and maelir
constexpr std::string_view kProgressText =
    "Als Gregor Samsa eines Morgens aus unruhigen Träumen erwachte, fand er sich in seinem Bett zu "
    "einem ungeheuren Ungeziefer verwandelt.";

constexpr auto kNumberOfWords = std::ranges::count(kProgressText, ' ') + 1;
static_assert(kNumberOfWords < 100);

// The last word, i.e., when it's done, is green
std::string
ProgressToString(uint8_t progress)
{
    const auto words = progress * kNumberOfWords / 100;
    size_t length = 0;

    if (words == kNumberOfWords)
    {
        const auto last_word = kProgressText.rfind(' ') + 1;

        // LVGL's syntax for colored text
        return fmt::format(
            "{}#00ff00 {}#", kProgressText.substr(0, last_word), kProgressText.substr(last_word));
    }

    for (auto word = 0; word < words; word++)
    {
        length = kProgressText.find(' ', length + 1);
    }

    return std::string(kProgressText.substr(0, length));
}

} // namespace

UpdateScreen::UpdateScreen(lv_display_t* display,
                           IScreenNavigator& navigator,
                           ApplicationState& state,
                           hal::IOtaUpdater& ota_updater)
    : ScreenBase(display, navigator)
    , m_state(state)
    , m_ota_updater(ota_updater)
{
    ui::StyleScreen(m_screen);
    lv_obj_set_style_pad_all(m_screen, kPadding, LV_PART_MAIN);

    m_label = ui::CreateLabel(m_screen, &message_font);
    lv_obj_set_width(m_label, lv_pct(100));
    lv_obj_set_style_text_align(m_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_long_mode(m_label, LV_LABEL_LONG_MODE_WRAP);
    lv_label_set_recolor(m_label, true);
    lv_obj_center(m_label);
}

std::optional<milliseconds>
UpdateScreen::Update()
{
    const auto progress = ProgressToString(m_state.Get<AS::ota::progress>());

    // Until the first word, to not be empty at the start of the upload
    ui::SetText(m_label, progress.empty() ? m_instructions.c_str() : progress.c_str());

    // The progress wakes the thread when it changes
    return std::nullopt;
}

void
UpdateScreen::HandleInput(const hal::IInput::Event&)
{
}

void
UpdateScreen::OnActivation()
{
    m_instructions = m_ota_updater.GetInstructions();
    m_state.Set<AS::ota::active>(true);
}
