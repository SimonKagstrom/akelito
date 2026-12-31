# State machine for the workout handler

Measures the distance, time, steps and pace of a workout, which is started, paused and stopped by
the UI through `AS::workout::control`. There's a fix while `AS::gps::status` is `kPositionValid`.
`AS::workout::mode` selects how the positions are averaged.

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
- **Stopped**: Wait for a workout. The last block is averaged when entering the state, and the
  values are cleared when leaving it. The mode is also read then, and is used for the whole workout
- **Starting**: Wait for a position to measure from, after a start or a pause. Normally passed
  directly, since there's already a fix
- **Tracking**: Average the position of each new `AS::gps::utc` (once a second) with
  `PositionAverager`, over blocks of 5 seconds when running and 2 when cycling. The straight line
  from the last average is added to the distance and the track when a block is done. Blocks with an
  average speed below 0.5 m/s count as standing still, and are skipped. In the raw mode, all samples
  are used as they are
- **FixLost**: Nothing is averaged. When there's a fix again, the straight line from the last
  average is added, as with the recorded track
- **Paused**: Nothing is measured. The last block is averaged when entering the state, and what's
  moved during the pause isn't added, since the next part starts from a new average

## Time, steps and pace
- The time runs in `Starting`, `Tracking` and `FixLost`, by the clock of the watch, not the GPS
- The steps are the increase of `AS::steps` during that time. They come in batches, every 6.4
  seconds, so the ones just before a pause aren't included, but the ones just before the start are
- The average pace is the time divided by the distance, for the whole workout
- The current pace is from the speed of the GPS, which reacts faster than the averaged positions. It's
  smoothed exponentially with a time constant of 8 seconds. Unknown when not in `Tracking`, and when
  standing still
- The values are written once a second, at whole seconds of the workout time
