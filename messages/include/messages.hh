// The list of all messages for radbuzz
#pragma once

#include "common_messages.hh"
#include "gadget_bridge_messages.hh"
#include "hal/i_input.hh"
#include "message_helpers.hh"
#include "ota_messages.hh"

#include <cstddef>
#include <cstdint>

namespace MSG
{

struct motion_detected
{
};

// The watch was turned to face up, e.g., to look at it. Not in standby mode
struct turned_face_up
{
};

enum class NavigationEvent : uint8_t
{
    kFar,
    kNear,
    kAt,
};

// Approaching the next turn. The turn itself is in AS::navigation
struct navigation_event
{
    NavigationEvent event;
};

// Start or stop the simulated navigation in demo mode, e.g., from the Qt simulator
struct demo_navigation
{
    bool active;
};

// A button or touch event, only sent while the screen is unlocked
struct input_event
{
    hal::IInput::Event event;
};

using AkelitoMessages = std::
    tuple<motion_detected, turned_face_up, navigation_event, demo_navigation, input_event>;


using AllMessages =
    ConcatMessages<CommonMessages, GadgetBridgeMessages, OtaMessages, AkelitoMessages>;

constexpr auto kMessageCount = std::tuple_size_v<AllMessages>;

template <typename T>
consteval uint8_t
IndexOf()
{
    return detail::IndexOfImpl<T, AllMessages>::Get();
}

} // namespace MSG
