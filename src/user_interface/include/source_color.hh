#pragma once

#include "fnv1a_hash.hh"

#include <array>
#include <cstdint>
#include <string_view>
#include <utility>

// The colors of the 8-color display, except black (the screen background)
enum class SourceColor : uint8_t
{
    kBlue,
    kGreen,
    kCyan,
    kRed,
    kMagenta,
    kYellow,
    kWhite,

    kValueCount,
};

/**
 * A color for a message source (the app name from Gadgetbridge, e.g., "Gmail"), so that sources
 * can be told apart without showing their names. Common apps get a fixed color, close to their
 * brand color, and others one from a hash of the name.
 */
inline SourceColor
SourceToColor(std::string_view source)
{
    // Not guessed from the hash, since a few names in seven colors often collide
    constexpr auto kKnownSources = std::array {
        std::pair {std::string_view("Gmail"), SourceColor::kRed},
        std::pair {std::string_view("WhatsApp"), SourceColor::kGreen},
        std::pair {std::string_view("Messenger"), SourceColor::kMagenta},
        std::pair {std::string_view("Messages"), SourceColor::kBlue},
        std::pair {std::string_view("SMS"), SourceColor::kBlue},
    };

    for (auto [name, color] : kKnownSources)
    {
        if (name == source)
        {
            return color;
        }
    }

    return static_cast<SourceColor>(Fnv1aHash(source) %
                                    static_cast<uint32_t>(SourceColor::kValueCount));
}

/** If the color is light, i.e., needs black text */
constexpr bool
IsLight(SourceColor color)
{
    return color == SourceColor::kGreen || color == SourceColor::kCyan ||
           color == SourceColor::kYellow || color == SourceColor::kWhite;
}
