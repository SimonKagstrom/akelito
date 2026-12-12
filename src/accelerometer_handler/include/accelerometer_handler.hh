#pragma once

#include "accelerometer_handler_state_machine_base.hh"
#include "application_state.hh"
#include "hal/i_accelerometer.hh"
#include "pooled_thread_base.hh"

/// Configures the accelerometer: samples for the step counting, or only motion in night mode
class AccelerometerHandler
    : public PooledThreadBase
    , public AccelerometerHandlerStateMachineBase<>
{
public:
    // MeasureSteps: about 6.4s between the watermark interrupts
    static constexpr auto kStepRate = hal::IAccelerometer::Rate::k12_5Hz;
    static constexpr uint8_t kStepWatermark = 80;

    // NightMode: about 0.3s until motion is detected
    static constexpr auto kNightRate = hal::IAccelerometer::Rate::k3_125Hz;

    AccelerometerHandler(hal::IAccelerometer& accelerometer, ApplicationState& application_state);

private:
    void OnStartup() final;
    std::optional<milliseconds> OnActivation() final;

    // State machine implementation
    void Enter(MeasureSteps&) final;
    void Enter(NightMode&) final;

    MeasureSteps::Next Evaluate(MeasureSteps&) final;
    NightMode::Next Evaluate(NightMode&) final;

    hal::IAccelerometer& m_accelerometer;
    ApplicationState& m_state;

    ListenerCookie m_accelerometer_listener;
    ListenerCookie m_state_listener;

    ApplicationState::PartialReadOnlyCache<AS::night_mode> m_state_cache;
};
