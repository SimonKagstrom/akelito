#pragma once

#include "debug_histogram.hh"
#include "screen_base.hh"

#include <span>

/**
 * Temporary: hourly histograms as QR codes, to get them to a computer by scanning them. The text
 * is one count per line, from 00:00 to 23:00. A tap shows the next histogram
 */
class HourlyHistogramScreen final : public ScreenBase
{
public:
    /// @param histograms at least one
    HourlyHistogramScreen(lv_display_t* display,
                          IScreenNavigator& navigator,
                          std::span<const DebugHistogram> histograms);

private:
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;

    void OnActivation() final;
    void OnDeactivation() final;

    // Read the current histogram into the QR code
    void Show();

    std::span<const DebugHistogram> m_histograms;

    // Only while shown, to not keep its buffer
    lv_obj_t* m_qrcode {nullptr};
    lv_obj_t* m_status_label {nullptr};
    uint8_t m_index {0};
};
