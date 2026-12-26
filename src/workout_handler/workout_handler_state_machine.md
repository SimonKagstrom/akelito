# State machine for the workout handler

Measures the distance, time, steps and pace of a workout, which is started, paused and stopped by
the UI through `AS::workout::control`. There's a fix while `AS::gps::status` is `kPositionValid`.

```mermaid
stateDiagram-v2
    [*] --> Stopped

    Stopped --> Starting : started

    Starting --> Tracking : fix
    Starting --> Paused : paused
    Starting --> Stopped : stopped

    Tracking --> FixLost : no fix
    Tracking --> Paused : paused
    Tracking --> Stopped : stopped

    FixLost --> Tracking : fix
    FixLost --> Paused : paused
    FixLost --> Stopped : stopped

    Paused --> Starting : resumed
    Paused --> Stopped : stopped
```

## States
- **Stopped**: Wait for a workout. The values are cleared when leaving the state
- **Starting**: Wait for a position to measure from, after a start or a pause. Normally passed
  directly, since there's already a fix
- **Tracking**: Add the speed times the time since the last sample to the distance, on each new
  `AS::gps::utc` (once a second). Speeds below 0.5 m/s count as standing still
- **FixLost**: The distance isn't updated. When there's a fix again, the distance from the last
  position is estimated from the speed before the fix was lost. It's at least the straight line, and
  at most 1.5 times that
- **Paused**: Nothing is measured. What's moved during the pause isn't added, since `Starting`
  begins from a new position

## Time, steps and pace
- The time runs in `Starting`, `Tracking` and `FixLost`, by the clock of the watch, not the GPS
- The steps are the increase of `AS::steps` during that time. They come in batches, every 6.4
  seconds, so the ones just before a pause aren't included, but the ones just before the start are
- The average pace is the time divided by the distance, for the whole workout
- The current pace is from the speed, smoothed exponentially with a time constant of 8 seconds.
  Unknown when not in `Tracking`, and when standing still
- The values are written once a second, at whole seconds of the workout time
