// The list of all messages for radbuzz
#pragma once

#include "common_messages.hh"
#include "gadget_bridge_messages.hh"
#include "message_helpers.hh"

#include <cstddef>
#include <cstdint>

namespace MSG
{

struct motion_detected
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

using AkelitoMessages = std::tuple<motion_detected, navigation_event>;


using AllMessages = ConcatMessages<CommonMessages, GadgetBridgeMessages, AkelitoMessages>;

constexpr auto kMessageCount = std::tuple_size_v<AllMessages>;

template <typename T>
consteval uint8_t
IndexOf()
{
    return detail::IndexOfImpl<T, AllMessages>::Get();
}

} // namespace MSG
