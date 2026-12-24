#include "casic.hh"
#include "test.hh"

#include <cstring>

namespace
{

// 2026-12-24 12:35:19 UTC, i.e., GPS week 2450 and 390937 s into it (with 18 leap seconds)
constexpr uint32_t kUtc = 1798115719;
constexpr GpsPosition kPosition {.latitude = 57.685f, .longitude = 11.943f};

template <typename T>
T
Field(const casic::Message<56>& message, size_t offset)
{
    T value;
    std::memcpy(&value, message.data() + 6 + offset, sizeof(value));

    return value;
}

} // namespace

TEST_SUITE_BEGIN("casic");

TEST_CASE("AID-INI with a position and time")
{
    // From an independent implementation, as Espruino's assisted GPS app
    constexpr casic::Message<56> kExpected {
        0xba, 0xce, 0x38, 0x00, 0x0b, 0x01, 0x00, 0x00, 0x00, 0x20, 0xae, 0xd7, 0x4c, 0x40,
        0x00, 0x00, 0x00, 0xe0, 0xd0, 0xe2, 0x27, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x64, 0xdc, 0x17, 0x41, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x50, 0x43, 0x47, 0x00, 0x00, 0x70, 0x42, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x92, 0x09, 0x00, 0x63, 0xac, 0xf0, 0x4a, 0xaf,
    };

    const auto message = casic::AidIni(kPosition, 50000, kUtc, 60);
    CHECK(message == kExpected);

    CHECK(Field<double>(message, 0) == doctest::Approx(57.685));
    CHECK(Field<double>(message, 8) == doctest::Approx(11.943));
    CHECK(Field<double>(message, 24) == 390937);
    CHECK(Field<uint16_t>(message, 52) == 2450);
    // Position and time valid, latitude/longitude, no height
    CHECK(Field<uint8_t>(message, 55) == 0x63);
}

TEST_CASE("AID-INI without a position or time")
{
    const auto position_only = casic::AidIni(kPosition, 50000, std::nullopt, 60);
    CHECK(Field<uint8_t>(position_only, 55) == 0x61);
    CHECK(Field<double>(position_only, 24) == 0);
    CHECK(Field<float>(position_only, 40) == 0);
    CHECK(Field<uint16_t>(position_only, 52) == 0);

    const auto time_only = casic::AidIni(std::nullopt, 50000, kUtc, 60);
    CHECK(Field<uint8_t>(time_only, 55) == 0x62);
    CHECK(Field<double>(time_only, 0) == 0);
    CHECK(Field<float>(time_only, 36) == 0);

    // Only the flags in the payload
    constexpr casic::Message<56> kEmpty {
        0xba, 0xce, 0x38, 0x00, 0x0b, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x60, 0x38, 0x00, 0x0b, 0x61,
    };
    CHECK(casic::AidIni(std::nullopt, 50000, std::nullopt, 60) == kEmpty);
}

TEST_SUITE_END();
