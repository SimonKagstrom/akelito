#include "track_recorder.hh"

#include "time_string.hh"

#include <algorithm>
#include <array>
#include <cstdio>
#include <fmt/format.h>
#include <utility>

namespace
{

std::string
PathIn(std::string_view directory, std::string_view name)
{
    return fmt::format("{}/{}", directory, name);
}

} // namespace

TrackRecorder::TrackRecorder(ApplicationState& state, const Filesystem& filesystem)
    : m_state(state)
    , m_filesystem(filesystem)
    , m_state_listener(m_state.AttachListener<AS::workout::control, AS::gps::utc>(GetNotifier()))
    , m_state_cache(m_state)
{
}

void
TrackRecorder::OnStartup()
{
    // Left from before a power loss
    for (const auto& entry : m_filesystem.ListDirectory(kCurrentDirectory))
    {
        if (!entry.is_directory)
        {
            MoveFromCurrent(entry.name);
        }
    }
}

std::optional<milliseconds>
TrackRecorder::OnActivation()
{
    // Only changes, since the UTC can be from an old fix when a workout is started
    m_new_utc = std::nullopt;
    m_state_cache.Pull().OnNewValue<AS::gps::utc>([this](auto utc) { m_new_utc = utc; });

    CountSteps();
    RunStateMachine();

    return std::nullopt;
}


// State machine implementation
void
TrackRecorder::Enter(Stopped&)
{
    m_track = {};
}

TrackRecorder::Stopped::Next
TrackRecorder::Evaluate(Stopped&)
{
    if (m_state.Get<AS::workout::control>() == WorkoutControl::kRunning)
    {
        return State::kStarting;
    }

    return kStay;
}


void
TrackRecorder::Enter(Starting&)
{
    m_track.mode = m_state.Get<AS::workout::mode>();
    m_track.averager = PositionAverager(m_track.mode);
    m_track.buffer.reserve(kSecondsPerWrite / PositionAverager::BlockSeconds(m_track.mode));
}

TrackRecorder::Starting::Next
TrackRecorder::Evaluate(Starting&)
{
    switch (m_state.Get<AS::workout::control>())
    {
    case WorkoutControl::kOff:
        return State::kStopped;
    case WorkoutControl::kPaused:
        return kStay;
    default:
        break;
    }

    RecordPosition();
    if (ShouldWrite())
    {
        return State::kCreatingFile;
    }

    return kStay;
}


void
TrackRecorder::Enter(CreatingFile&)
{
    // The name before removing any tracks, so that it's not used twice
    m_track.name = NextName(m_track.start_utc);
    FreeUpSpace();
}

TrackRecorder::CreatingFile::Next
TrackRecorder::Evaluate(CreatingFile&)
{
    return State::kRecording;
}


void
TrackRecorder::Enter(Recording&)
{
    // The first minute, for a new file
    Write();
}

TrackRecorder::Recording::Next
TrackRecorder::Evaluate(Recording&)
{
    switch (m_state.Get<AS::workout::control>())
    {
    case WorkoutControl::kOff:
        return State::kFinishing;
    case WorkoutControl::kPaused:
        return State::kPaused;
    default:
        break;
    }

    RecordPosition();
    if (ShouldWrite())
    {
        Write();
    }

    return kStay;
}


void
TrackRecorder::Enter(Paused&)
{
    FlushAverage();
    Write();
}

TrackRecorder::Paused::Next
TrackRecorder::Evaluate(Paused&)
{
    switch (m_state.Get<AS::workout::control>())
    {
    case WorkoutControl::kOff:
        return State::kFinishing;
    case WorkoutControl::kRunning:
        return State::kRecording;
    default:
        break;
    }

    return kStay;
}


void
TrackRecorder::Enter(Finishing&)
{
    FlushAverage();
    Write();
    if (!m_track.name.empty())
    {
        MoveFromCurrent(m_track.name);
    }
}

TrackRecorder::Finishing::Next
TrackRecorder::Evaluate(Finishing&)
{
    return State::kStopped;
}


void
TrackRecorder::CountSteps()
{
    const auto steps = m_state.Get<AS::steps>();

    // The ones when cycling are mostly bumps in the road
    if (m_running_steps && m_track.mode != WorkoutMode::kCycling)
    {
        m_track.steps += steps - *m_running_steps;
    }

    m_running_steps = m_state.Get<AS::workout::control>() == WorkoutControl::kRunning
                          ? std::optional(steps)
                          : std::nullopt;
}

void
TrackRecorder::RecordPosition()
{
    const auto utc = std::exchange(m_new_utc, std::nullopt);
    if (!utc || m_state.Get<AS::gps::status>() != GpsStatus::kPositionValid)
    {
        return;
    }

    if (m_track.start_utc == 0)
    {
        m_track.start_utc = *utc;
    }
    // Once a second
    m_track.unwritten_seconds++;

    for (const auto& average : m_track.averager.Add(*utc, *m_state.Get<AS::gps::position>()))
    {
        AddToBuffer(average);
    }
}

void
TrackRecorder::FlushAverage()
{
    if (const auto average = m_track.averager.Flush())
    {
        AddToBuffer(*average);
    }
}

void
TrackRecorder::AddToBuffer(const AveragedPosition& average)
{
    m_track.buffer.emplace_back(TrackPoint {.utc = average.utc,
                                            .position = average.position,
                                            .steps = m_track.steps,
                                            .altitude = average.altitude,
                                            .hdop = average.hdop});
}

bool
TrackRecorder::ShouldWrite() const
{
    return m_track.unwritten_seconds >= kSecondsPerWrite && !m_track.buffer.empty();
}

void
TrackRecorder::Write()
{
    m_track.unwritten_seconds = 0;
    if (m_track.buffer.empty())
    {
        return;
    }

    // Not kept open, since the next write is a minute later
    auto writer =
        m_track.name.empty()
            ? std::nullopt
            : TrackFileWriter::Open(m_filesystem, PathIn(kCurrentDirectory, m_track.name));
    if (!writer || !writer->Write(m_track.buffer))
    {
        // Dropped, so that the buffer doesn't grow without bounds
        printf("TrackRecorder: can't write '%s', dropping %u positions\n",
               m_track.name.c_str(),
               static_cast<unsigned>(m_track.buffer.size()));
    }

    m_track.buffer.clear();
}

std::string
TrackRecorder::NextName(uint32_t utc) const
{
    auto date = ClockToIsoDateString(utc, 0);
    std::erase(date, '-');

    auto letter = 'a';
    for (const auto directory : std::array {kTracksDirectory, kCurrentDirectory})
    {
        for (const auto& entry : m_filesystem.ListDirectory(directory))
        {
            if (entry.name.size() > date.size() && entry.name.starts_with(date))
            {
                letter = std::max(letter, static_cast<char>(entry.name[date.size()] + 1));
            }
        }
    }

    // A single letter, as Gadgetbridge expects
    if (letter > 'z')
    {
        return "";
    }

    return fmt::format("{}{}{}", date, letter, kExtension);
}

void
TrackRecorder::FreeUpSpace() const
{
    // Sorted, so the oldest is first
    for (const auto& entry : m_filesystem.ListDirectory(kTracksDirectory))
    {
        const auto space = m_filesystem.FreeSpace();
        if (!space || *space >= kMinimumFreeSpace)
        {
            return;
        }

        if (!entry.is_directory)
        {
            printf("TrackRecorder: removing %s to free up space\n", entry.name.c_str());
            m_filesystem.Remove(PathIn(kTracksDirectory, entry.name));
        }
    }
}

void
TrackRecorder::MoveFromCurrent(std::string_view name) const
{
    const auto current = PathIn(kCurrentDirectory, name);

    // E.g., when the power was lost during the first write. The file is closed before it's removed
    const auto size = [this, &current]() -> std::optional<size_t> {
        auto file = m_filesystem.OpenReadOnly(current);

        return file ? file->Size() : std::nullopt;
    }();
    if (size == 0)
    {
        m_filesystem.Remove(current);
        return;
    }

    if (!m_filesystem.Move(current, PathIn(kTracksDirectory, name)))
    {
        printf("TrackRecorder: can't move %s\n", current.c_str());
    }
}
