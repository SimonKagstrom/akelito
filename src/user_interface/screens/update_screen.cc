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
                           os::TimerManager& timer_manager,
                           ApplicationState& state,
                           hal::IOtaUpdater& ota_updater)
    : DismissibleScreen(display, navigator, timer_manager, state)
    , m_ota_updater(ota_updater)
{
    // As the other messages from the watch itself
    SetColor(SourceToColor("Akelito"));
    SetTitle("OTA update");

    // On the full screen, instead of the bar and the instructions
    m_progress_label = ui::CreateLabel(m_screen, &message_font);
    lv_obj_set_floating(m_progress_label, true);
    lv_obj_set_width(m_progress_label, lv_pct(100));
    lv_obj_set_style_pad_hor(m_progress_label, kPadding, LV_PART_MAIN);
    lv_obj_set_style_text_align(m_progress_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_long_mode(m_progress_label, LV_LABEL_LONG_MODE_WRAP);
    lv_label_set_recolor(m_progress_label, true);
    lv_obj_center(m_progress_label);
    lv_obj_set_hidden(m_progress_label, true);
}

std::optional<milliseconds>
UpdateScreen::Update()
{
    const auto progress = ProgressToString(m_state.Get<AS::ota::progress>());

    // From the first word, to not be empty at the start of the upload
    if (const auto shows_progress = !progress.empty(); shows_progress != m_shows_progress)
    {
        m_shows_progress = shows_progress;
        ShowContents(!shows_progress);
        lv_obj_set_hidden(m_progress_label, !shows_progress);
    }
    ui::SetText(m_progress_label, progress.c_str());

    // The progress wakes the thread when it changes
    return DismissibleScreen::Update();
}

void
UpdateScreen::HandleInput(const hal::IInput::Event& event)
{
    if (!m_shows_progress)
    {
        DismissibleScreen::HandleInput(event);
    }
}

void
UpdateScreen::OnActivation()
{
    SetBody(m_ota_updater.GetInstructions().c_str());
}

void
UpdateScreen::OnDismissed()
{
    // Also closes the screen, as when it times out
    m_state.Set<AS::ota::active>(false);
}
