#pragma once

#include "application_state.hh"
#include "base_thread.hh"
#include "filesystem.hh"
#include "position_averager.hh"
#include "track_file.hh"
#include "track_recorder_state_machine_base.hh"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/**
 * @brief Records the positions and steps of workouts to track files (see track_file.hh)
 *
 * While AS::workout::control is kRunning and there's a fix, the position of each new AS::gps::utc
 * (once a second) is averaged by PositionAverager (for the AS::workout::mode at the start), as in
 * the WorkoutHandler. The averages are recorded, i.e., one every PositionAverager::BlockSeconds()
 * while moving. They are buffered, and written each kSecondsPerWrite. Workouts which end before the
 * first write are thrown away.
 *
 * The files are named from the UTC date of the first position, and a letter: 20261226a.trk,
 * 20261226b.trk etc, so the names are always increasing. They are in tracks/current while
 * recording, and moved to tracks when the workout is stopped, or at startup (i.e., after a power
 * loss). The oldest tracks are removed when the filesystem is almost full.
 */
class TrackRecorder : public os::BaseThread, public TrackRecorderStateMachineBase<TrackRecorder>
{
public:
    /// The finished tracks
    static constexpr auto kTracksDirectory = std::string_view("tracks");
    /// The track being recorded
    static constexpr auto kCurrentDirectory = std::string_view("tracks/current");
    static constexpr auto kExtension = std::string_view(".trk");

    /// Recorded between the writes, which is also what's lost if the power is
    static constexpr uint32_t kSecondsPerWrite = 60;
    /// Made available for each new track. About 36 hours when running, and 7 in the raw mode
    static constexpr uint64_t kMinimumFreeSpace = 512 * 1024;

    TrackRecorder(ApplicationState& state, const Filesystem& filesystem);

private:
    friend TrackRecorderStateMachineBase;

    // Of the whole workout. Reset when it's stopped
    struct Track
    {
        // The filename, set when the file is created
        std::string name;
        // Not yet written
        std::vector<TrackRecord> buffer;
        // From when it was started
        WorkoutMode mode {WorkoutMode::kRunning};
        PositionAverager averager {WorkoutMode::kRunning};
        // Of the first position
        uint32_t start_utc {0};
        // Without the pauses. Always 0 when cycling
        uint32_t steps {0};
        // Recorded since the last write. Also when standing still, which adds nothing to the buffer
        uint32_t unwritten_seconds {0};
    };

    void OnStartup() final;
    std::optional<milliseconds> OnActivation() final;

    // State machine implementation
    void Enter(Stopped&);
    Stopped::Next Evaluate(Stopped&);

    void Enter(Starting&);
    Starting::Next Evaluate(Starting&);

    void Enter(CreatingFile&);
    CreatingFile::Next Evaluate(CreatingFile&);

    void Enter(Recording&);
    Recording::Next Evaluate(Recording&);

    void Enter(Paused&);
    Paused::Next Evaluate(Paused&);

    void Enter(Finishing&);
    Finishing::Next Evaluate(Finishing&);

    // Add the steps since the last activation, if the workout was running then. Not from
    // AS::workout::steps, which can still be from the last workout when this one starts
    void CountSteps();
    // Average the current position, if it's new and valid
    void RecordPosition();
    // Add the last average to the buffer, at a pause or the stop
    void FlushAverage();
    void AddToBuffer(const AveragedPosition& average);
    // If there's something to write, and it's time to do it
    bool ShouldWrite() const;
    // Write the buffer to the file, if there's anything in it
    void Write();

    // The next unused one, or empty if there are none left for the date
    std::string NextName(uint32_t utc) const;
    // Remove the oldest tracks if needed
    void FreeUpSpace() const;
    void MoveFromCurrent(std::string_view name) const;

    ApplicationState& m_state;
    const Filesystem& m_filesystem;
    ListenerCookie m_state_listener;
    ApplicationState::PartialReadOnlyCache<AS::gps::utc> m_state_cache;

    // Received in this activation, and not yet recorded
    std::optional<uint32_t> m_new_utc;
    // AS::steps at the last activation. Only while the workout is running
    std::optional<uint32_t> m_running_steps;
    Track m_track;
};
