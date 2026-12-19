# State machine for the input and the screen lock

```mermaid
stateDiagram-v2
    [*] --> Armed

    Off --> Armed : Not night mode
    Off --> Unlocked : Button released, or unlocked elsewhere

    Armed --> Unlocked : Double tap, button released, or unlocked elsewhere
    Armed --> Off : Night mode

    Unlocked --> InputDetected : Button or touch event
    Unlocked --> Armed : Screen locked, not night mode
    Unlocked --> Off : Screen locked in night mode

    InputDetected --> Unlocked : Button and touch released, or screen locked
```

## States
- **Off**: Locked, with the touch screen suspended. Only the button unlocks
- **Armed**: Locked, with the touch screen in its low-power scan. Touches are not reported, and a double tap unlocks.
  Later on, entered when the watch is tilted face up, and left on a timeout
- **Unlocked**: Waiting for input, with the touch screen at full rate. The screen is locked after a timeout, which restarts each
  time the state is entered
- **InputDetected**: Unlocked, while the button or the screen is pressed. Button and touch
  events are reported. No timeout, so the screen isn't locked mid-input

The transitions out of Off and Armed into Unlocked clear `screen_locked`. Each input event is
offered to the state machine once, and is consumed by the state which handles it. Unlocked
leaves it for InputDetected.
