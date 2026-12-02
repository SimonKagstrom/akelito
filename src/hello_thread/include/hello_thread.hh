#pragma once

#include "base_thread.hh"

/**
 * @brief Prints a message every second, to show that the threads and timers work
 */
class HelloThread : public os::BaseThread
{
private:
    void OnStartup() final;
    std::optional<milliseconds> OnActivation() final;

    os::TimerHandle m_timer;
    unsigned m_count {0};
};
