#pragma once

#include <cstdint>
#include <lvgl.h>

// The colors of the 8-color (3-bit RGB) display. Pure colors, which are shown as they are
namespace ui
{

/** A color from 3-bit RGB (red in bit 2, blue in bit 0), e.g., a CalendarEvent::color */
constexpr lv_color_t
Rgb3Color(uint8_t rgb)
{
    return lv_color_t {
        .blue = static_cast<uint8_t>(rgb & 0b001 ? 255 : 0),
        .green = static_cast<uint8_t>(rgb & 0b010 ? 255 : 0),
        .red = static_cast<uint8_t>(rgb & 0b100 ? 255 : 0),
    };
}

constexpr auto kBlack = Rgb3Color(0b000);
constexpr auto kBlue = Rgb3Color(0b001);
constexpr auto kGreen = Rgb3Color(0b010);
constexpr auto kCyan = Rgb3Color(0b011);
constexpr auto kRed = Rgb3Color(0b100);
constexpr auto kMagenta = Rgb3Color(0b101);
constexpr auto kYellow = Rgb3Color(0b110);
constexpr auto kWhite = Rgb3Color(0b111);

} // namespace ui
