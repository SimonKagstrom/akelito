#pragma once

#include "messages.hh"
#include "screen_base.hh"

/**
 * Shows the caller while the phone rings. No input for now, i.e., the call is answered or
 * declined on the phone, which ends it here
 */
class IncomingCallScreen final : public ScreenBase
{
public:
    IncomingCallScreen(lv_display_t* display, IScreenNavigator& navigator);

    void SetCaller(const MSG::incoming_call& call);

private:
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;

    lv_obj_t* m_phone_icon_label {nullptr};
    lv_obj_t* m_name_label {nullptr};
    lv_obj_t* m_number_label {nullptr};
};
