#include "application_state.hh"
#include "ble_connection.hh"
#include "ble_server_zephyr.hh"
#include "gadget_bridge.hh"
#include "hello_thread.hh"
#include "job_pool_thread.hh"
#include "messages.hh"
#include "post_office.hh"

#include <memory>

int
main()
{
    // On the heap, since the main stack is small and these grow with the application
    auto application_state = std::make_unique<ApplicationState>();
    auto post_office = std::make_unique<PostOffice<MSG::AllMessages>>();

    auto hello = std::make_unique<HelloThread>();

    hello->Start("hello");

    // All BLE handling in the same context. The connection first, since it starts the server.
    // Gadgetbridge recognizes the device as a Bangle.js from the name prefix
    auto ble_server = std::make_unique<BleServerZephyr>("Bangle.js akelito");
    auto ble_pool = std::make_unique<JobPoolThread>();
    ble_pool->AttachPooledThread(std::make_unique<BleConnection>(*ble_server, *application_state));
    ble_pool->AttachPooledThread(
        std::make_unique<GadgetBridge>(*ble_server, *application_state, *post_office));

    // A guess, for the JSON parsing. To measure on the watch
    ble_pool->Start("ble", os::ThreadCore::kCore0, os::ThreadPriority::kNormal, 4096);

    // Nothing more to do here
    while (true)
    {
        os::Sleep(1h);
    }
}
