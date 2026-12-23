#pragma once

#include <cstdint>
#include <memory>

/**
 * @brief A low hum while the vibration motor runs, louder with a higher duty cycle
 *
 * Silent if built without Qt Multimedia, or without an audio output. Call from the GUI thread.
 */
class MotorSound
{
public:
    MotorSound();
    ~MotorSound();

    /** The duty cycle of the motor, 0-100 */
    void SetLevel(uint8_t percent);

private:
    class Impl;

    std::unique_ptr<Impl> m_impl;
};
