#pragma once

#include "application_state.hh"
#include "pooled_thread_base.hh"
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
 * The distance comes from the speed of the GPS, which is less noisy than its positions. The values
 * in AS::workout are updated once a second, all at the same time.
 *
 * The exception is AS::workout::track, which comes from the positions, and is updated with each new
 * one while moving. Its changes are seen in AS::workout::track_generation, along with the others.
 */
class WorkoutHandler : public PooledThreadBase,
                       public WorkoutHandlerStateMachineBase<WorkoutHandler, WorkoutHandlerData>
{
public:
    /// In m/s. Slower is standing still, since the GPS speed is seldom exactly zero
    static constexpr float kMinimumSpeed = 0.5f;
    /// Of the smoothing of the current pace
    static constexpr auto kPaceTimeConstant = 8s;
    /// In seconds per km. Slower is shown as unknown
    static constexpr uint32_t kSlowestPace = 3600;
    /// The longest estimated way without a fix, relative to the straight line
    static constexpr float kMaximumDetour = 1.5f;

    explicit WorkoutHandler(ApplicationState& state);

    /// The pace in seconds per km, or 0 (unknown) if it's kSlowestPace or slower
    static uint32_t ToPace(float meters, milliseconds time);

    /**
     * @brief Estimate the distance moved without a fix, from the speed before it was lost
     *
     * @param straight_line the meters between the positions before and after
     * @param speed the speed before, in m/s
     * @param time the time between the positions
     *
     * @return the distance in meters, from the straight line up to kMaximumDetour times it
     */
    static float EstimateDistance(float straight_line, float speed, milliseconds time);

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

    // Kept in FixLost, to estimate the distance from. Reset after a start or a pause
    struct Sample
    {
        GpsPosition position;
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

    // Add the movement since the last sample, if there's a new one
    void HandleSample(Tracking& tracking);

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
};
