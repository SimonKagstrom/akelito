#pragma once

#include "screen_base.hh"

/**
 * Temporary: the wakeups per hour (hal::IWakeupHistogram) as a QR code, to get them to a computer
 * by scanning it. The text is one count per line, from 00:00 to 23:00
 */
class WakeupHistogramScreen final : public ScreenBase
{
public:
    WakeupHistogramScreen(lv_display_t* display, IScreenNavigator& navigator);

private:
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;

    void OnActivation() final;
    void OnDeactivation() final;

    // Only while shown, to not keep its buffer
    lv_obj_t* m_qrcode {nullptr};
    lv_obj_t* m_status_label {nullptr};
};
