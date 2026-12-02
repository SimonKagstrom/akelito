#include "hello_thread.hh"

#include <cstdio>

void
HelloThread::OnStartup()
{
    m_timer = StartTimer(1s, [this]() -> std::optional<milliseconds> {
        printf("Hello from a BaseThread at %u ms, %u\n",
               static_cast<unsigned>(os::GetTimeStamp().count()),
               m_count++);
        return 1s;
    });
}

std::optional<milliseconds>
HelloThread::OnActivation()
{
    return std::nullopt;
}
