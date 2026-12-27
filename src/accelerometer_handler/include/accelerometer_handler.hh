#pragma once

#include "accelerometer_handler_state_machine_base.hh"
#include "application_state.hh"
#include "hal/i_accelerometer.hh"
#include "messages.hh"
#include "pooled_thread_base.hh"
#include "post_office.hh"

#include <optional>

/// Configures the accelerometer: samples for the step counting, or only motion in standby mode
class AccelerometerHandler : public PooledThreadBase,
                             public AccelerometerHandlerStateMachineBase<AccelerometerHandler>
{
public:
    // MeasureSteps: about 6.4s between the watermark interrupts
    static constexpr auto kStepRate = hal::IAccelerometer::Rate::k12_5Hz;
    static constexpr uint8_t kStepWatermark = 80;
    // Peak-to-peak on any axis over a batch, above the 8-bit noise (15.6 mg per count)
    static constexpr int16_t kMotionRangeMg = 100;
    // Within 45 degrees of horizontal (1000 * sin(45)), to include the watch tilted towards the
    // wearer. The duration filters out an arm passing by
    static constexpr auto kFaceUp =
        hal::IAccelerometer::FaceUp {.duration = 300ms, .max_tilt_mg = 707};
    // The steps are sent to the phone at the clock's multiples of this, as the Bangle.js
    static constexpr uint32_t kSendStepsIntervalSeconds = 10 * 60;

    // StandbyMode: about 0.3s until motion is detected
    static constexpr auto kStandbyRate = hal::IAccelerometer::Rate::k3_125Hz;
    // On the bench, a pick-up tilts the watch well over this. 1/16g steps
    static constexpr uint16_t kStandbyMotionThresholdMg = 125;
    static constexpr auto kStandbyMotionDuration = 0ms;

    AccelerometerHandler(hal::IAccelerometer& accelerometer,
                         ApplicationState& application_state,
                         PostOffice<MSG::AllMessages>& post_office);

private:
    friend AccelerometerHandlerStateMachineBase;

    void OnStartup() final;
    std::optional<milliseconds> OnActivation() final;

    // MeasureSteps: updates AS::in_motion and the steps from the samples
    void ProcessEvents(const hal::IAccelerometer::Events& events);

    // State machine implementation
    void Enter(ResetSteps&);
    ResetSteps::Next Evaluate(ResetSteps&);

    void Enter(MeasureSteps&);
    MeasureSteps::Next Evaluate(MeasureSteps&);

    void Enter(StandbyMode&);
    StandbyMode::Next Evaluate(StandbyMode&);

    hal::IAccelerometer& m_accelerometer;
    ApplicationState& m_state;
    PostOffice<MSG::AllMessages>& m_post_office;

    ListenerCookie m_accelerometer_listener;
    ListenerCookie m_state_listener;

    ApplicationState::PartialReadOnlyCache<AS::standby_mode> m_state_cache;

    // The last of the previous batch
    std::optional<hal::IAccelerometer::Sample> m_last_sample;

    // The local day of AS::steps_since_midnight (0 while the time is unknown). Kept over
    // standby mode, so they are reset when woken after midnight
    int32_t m_day {0};
    // The clock / kSendStepsIntervalSeconds when the steps were last sent (0 while unknown), i.e.,
    // the period of the steps since then
    uint32_t m_send_steps_period {0};
    // AS::steps when they were last sent
    uint32_t m_sent_steps {0};
};
