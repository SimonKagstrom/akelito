# State machine for the track recorder

Records the positions of a workout, which is started, paused and stopped by the UI through
`AS::workout::control`. The position of each new `AS::gps::utc` (once a second) is averaged while
the workout is running and there's a fix, as in the workout handler. The averages are recorded while
moving, along with the steps so far, without the pauses. There's one for each 5 seconds when running,
and for each 2 when cycling, which has no steps. In the raw mode, all positions are recorded as they
are.

```mermaid
stateDiagram-v2
    [*] --> Stopped

    Stopped --> Starting : started

    Starting --> CreatingFile : a minute recorded
    Starting --> Stopped : stopped

    CreatingFile --> Recording : created

    Recording --> Paused : paused
    Recording --> Finishing : stopped

    Paused --> Recording : resumed
    Paused --> Finishing : stopped

    Finishing --> Stopped : finished
```

## States
- **Stopped**: Wait for a workout. Nothing is kept in memory
- **Starting**: Read `AS::workout::mode`, which is used for the whole workout. Record the first
  minute, only in memory. If the workout is stopped before that, or without having moved, it's thrown
  away. Pauses are handled in the state, since there's no file to write to yet
- **CreatingFile**: Select the name of the track, and remove the oldest tracks if the filesystem is
  almost full
- **Recording**: Record in memory, and write to the file once a minute. Seconds without a fix
  don't count
- **Paused**: Average the last block, and write what's in memory, since the pause can be long.
  Nothing is recorded
- **Finishing**: Average the last block, write what's in memory, and move the file from the current
  track to the finished ones
