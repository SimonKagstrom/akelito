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

using AkelitoMessages = std::tuple<motion_detected>;


using AllMessages = ConcatMessages<CommonMessages, GadgetBridgeMessages, AkelitoMessages>;

constexpr auto kMessageCount = std::tuple_size_v<AllMessages>;

template <typename T>
consteval uint8_t
IndexOf()
{
    return detail::IndexOfImpl<T, AllMessages>::Get();
}

} // namespace MSG
