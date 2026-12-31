#pragma once

#include "application_state.hh"
#include "pooled_thread_base.hh"
#include "position_averager.hh"
#include "position_offset.hh"
#include "workout_handler_state_machine_base.hh"

#include <optional>

struct WorkoutHandlerData : WorkoutHandlerStateMachineData
{
    struct Tracking : WorkoutHandlerStateMachineData::Tracking
    {
        // AS::gps::utc of the last sample, to detect new ones
        uint32_t last_utc {0};
    };
};

/**
 * @brief Measures the distance, time, steps and pace of a workout, while AS::workout::control is
 * kRunning
 *
 * The distance and AS::workout::track come from the positions, averaged by PositionAverager (for
 * the AS::workout::mode at the start) as the TrackRecorder does, so that the distance is the same
 * as that of the recorded track. It's the straight lines between the averages, also over a lost
 * fix, but not over pauses.
 *
 * The values in AS::workout are updated once a second, all at the same time. The distance and the
 * track change with each average, i.e., every PositionAverager::BlockSeconds(). The changes of the
 * track are seen in AS::workout::track_generation.
 */
class WorkoutHandler : public PooledThreadBase,
                       public WorkoutHandlerStateMachineBase<WorkoutHandler, WorkoutHandlerData>
{
public:
    /// In m/s. Slower is standing still, for the current pace
    static constexpr float kMinimumSpeed = PositionAverager::kMinimumSpeed;
    /// Of the smoothing of the current pace
    static constexpr auto kPaceTimeConstant = 8s;
    /// In seconds per km. Slower is shown as unknown
    static constexpr uint32_t kSlowestPace = 3600;

    explicit WorkoutHandler(ApplicationState& state);

    /// The pace in seconds per km, or 0 (unknown) if it's kSlowestPace or slower
    static uint32_t ToPace(float meters, milliseconds time);

private:
    friend WorkoutHandlerStateMachineBase;

    // Of the whole workout. Reset when a new one is started
    struct Totals
    {
        // In meters
        float distance {0};
        // Until the last pause, i.e., without m_running_time
        milliseconds time {0};
        // As the time
        uint32_t steps {0};
        // The first position, which AS::workout::track is relative to
        std::optional<GpsPosition> start;
        // After the last change of AS::workout::track
        uint32_t track_generation {0};
    };

    // While the workout time runs, i.e., in Starting, Tracking and FixLost
    struct RunningTime
    {
        milliseconds started_at;
        // AS::steps at the start
        uint32_t start_steps;
        os::TimerHandle second_timer;
    };

    // For the current pace. Reset when the tracking starts
    struct Sample
    {
        milliseconds at;
        // Smoothed, in m/s. Not set when the tracking starts, which is often at a standstill
        std::optional<float> speed;
    };

    std::optional<milliseconds> OnActivation() final;

    // State machine implementation
    void Enter(Stopped&);
    Stopped::Next Evaluate(Stopped&);
    void Exit(Stopped&);

    void Enter(Starting&);
    Starting::Next Evaluate(Starting&);

    void Enter(Tracking& tracking);
    Tracking::Next Evaluate(Tracking& tracking);

    FixLost::Next Evaluate(FixLost&);

    void Enter(Paused&);
    Paused::Next Evaluate(Paused&);

    bool HasFix() const;
    // In m/s, or 0 when standing still
    float GetSpeed() const;

    // Average the sample, if there's a new one
    void HandleSample(Tracking& tracking);
    // Add the line from the last average
    void AddAverage(const AveragedPosition& average);
    // The last average of a part of the workout, before a pause or the stop
    void EndPart();

    // The position relative to the start of the workout. The first one is the start
    PositionOffset OffsetFromStart(const GpsPosition& position);

    void StartTime();
    void StopTime();
    milliseconds Elapsed() const;
    uint32_t Steps() const;

    // Write the values to the application state
    void Publish();

    ApplicationState& m_state;
    ListenerCookie m_state_listener;

    Totals m_totals;
    std::optional<RunningTime> m_running_time;
    std::optional<Sample> m_last_sample;
    // For the mode of the workout, from when it was started
    PositionAverager m_averager {WorkoutMode::kRunning};
    // Of the current part of the workout, i.e., since the start or the last pause
    std::optional<GpsPosition> m_last_average;
};
