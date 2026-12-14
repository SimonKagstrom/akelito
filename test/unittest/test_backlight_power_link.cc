#include "backlight_power_link.hh"
#include "hal/mock/mock_display_brightness.hh"
#include "hal/mock/mock_power_control.hh"
#include "test.hh"

#include <memory>

using trompeloeil::_;

TEST_SUITE_BEGIN("backlight_power_link");

SCENARIO("the object follows the backlight")
{
    MockDisplayBrightness backlight;
    MockPowerControl object;
    std::unique_ptr<BacklightPowerLink> link;

    GIVEN("a newly created link")
    {
        {
            REQUIRE_CALL(object, Suspend());
            link = std::make_unique<BacklightPowerLink>(backlight, object);
        }

        WHEN("the backlight is lit")
        {
            trompeloeil::sequence seq;

            THEN("the object is resumed before the backlight is lit")
            {
                REQUIRE_CALL(object, Resume()).IN_SEQUENCE(seq);
                REQUIRE_CALL(backlight, SetBrightness(100)).IN_SEQUENCE(seq);
                link->SetBrightness(100);
            }
        }

        AND_WHEN("the brightness is changed while lit")
        {
            {
                REQUIRE_CALL(object, Resume());
                REQUIRE_CALL(backlight, SetBrightness(100));
                link->SetBrightness(100);
            }

            THEN("the object isn't resumed again")
            {
                REQUIRE_CALL(backlight, SetBrightness(50));
                link->SetBrightness(50);
            }

            AND_WHEN("the backlight is turned off")
            {
                trompeloeil::sequence seq;

                THEN("the object is suspended after the backlight is off")
                {
                    REQUIRE_CALL(backlight, SetBrightness(0)).IN_SEQUENCE(seq);
                    REQUIRE_CALL(object, Suspend()).IN_SEQUENCE(seq);
                    link->SetBrightness(0);
                }
            }
        }

        AND_WHEN("the backlight is turned off while off")
        {
            THEN("the object isn't suspended again")
            {
                REQUIRE_CALL(backlight, SetBrightness(0));
                link->SetBrightness(0);
            }
        }
    }
}

TEST_SUITE_END();
