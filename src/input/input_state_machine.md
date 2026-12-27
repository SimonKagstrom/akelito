# State machine for the input and the screen lock

```mermaid
stateDiagram-v2
    [*] --> Armed

    Off --> Armed : Turned face up, not standby mode
    Off --> Unlocked : Button released, or unlocked elsewhere

    Armed --> Unlocked : Double tap, button released, or unlocked elsewhere
    Armed --> Armed : Turned face up again
    Armed --> Off : Timeout, or standby mode

    Unlocked --> InputDetected : Button or touch event
    Unlocked --> Armed : Screen locked, not standby mode
    Unlocked --> Off : Screen locked in standby mode

    InputDetected --> Unlocked : Button and touch released, or screen locked
```

## States
- **Off**: Locked, with the touch screen suspended. Only the button unlocks
- **Armed**: Locked, with the touch screen in its low-power scan. Touches are not reported, and a
  double tap unlocks. Left after a timeout, which restarts each time the state is entered, so that
  the touch screen is only on when the watch is likely looked at
- **Unlocked**: Waiting for input, with the touch screen at full rate. The screen is locked after a
  timeout, which restarts each time the state is entered
- **InputDetected**: Unlocked, while the button or the screen is pressed. Button and touch
  events are reported. No timeout, so the screen isn't locked mid-input

Turning face up is an event (`MSG::turned_face_up`), not a state. A watch left face up on a table
therefore goes to Off, and must be picked up, or the button pressed.

The transitions out of Off and Armed into Unlocked clear `screen_locked`. Each input event is
offered to the state machine once, and is consumed by the state which handles it. Unlocked
leaves it for InputDetected.
