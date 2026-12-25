# State machine for the GPS reader

The GPS is powered in all states but `Off`, and its data is read before the state machine is run.
There is data while something has been received during the last 5 seconds, and a position likewise.

```mermaid
stateDiagram-v2
    [*] --> Off

    Off --> Silent : enabled

    Silent --> Off : disabled
    Silent --> SendingHint : data
    Silent --> Fix : position

    SendingHint --> NoFix : sent

    NoFix --> Lingering : disabled
    NoFix --> Silent : no data
    NoFix --> Fix : position

    Fix --> Lingering : disabled
    Fix --> Silent : no data
    Fix --> NoFix : no position

    Lingering --> NoFix : enabled
    Lingering --> Off : 1 minute
```

## States
- **Off**: Save the last fix if there was one, and turn off the power. The power is turned on when
  leaving the state
- **Silent**: Wait for the GPS to send something, after it's been powered on, or has gone silent
- **SendingHint**: Send the time and last fix to the GPS, which has (re)started
- **NoFix**: The GPS sends data, but has no position
- **Fix**: The position is valid
- **Lingering**: Disabled, and `AS::gps::status` is silent, but the GPS is still on. This avoids a
  new search if it's soon enabled again, which goes via `NoFix` directly to `Fix` if there's still a
  position
