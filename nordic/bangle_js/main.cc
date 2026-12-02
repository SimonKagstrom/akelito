#include "hello_thread.hh"

#include <memory>

int
main()
{
    auto hello = std::make_unique<HelloThread>();

    hello->Start("hello");

    // Nothing more to do here
    while (true)
    {
        os::Sleep(1h);
    }
}
