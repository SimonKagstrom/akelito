# State machine for vibrations

The vibration itself is run by `Vibration`, so `Message` and `Charging` only start it and
return to `Idle` directly. The navigation states stay until their pattern has ended, so that
nothing cuts it short (which would change its meaning).

In `Idle`, an incoming call goes first, then navigation, messages and the charger.

```mermaid
stateDiagram-v2
    [*] --> Idle

    Idle --> IncomingCall
    Idle --> Message
    Idle --> Charging
    Idle --> TurnLeft
    Idle --> TurnRight
    Idle --> DestinationReached

    Charging --> Idle

    Message --> Idle

    IncomingCall --> Idle : Call answered/rejected

    TurnLeft --> Idle : Pattern done
    TurnRight --> Idle : Pattern done
    DestinationReached --> Idle : Pattern done
```

## States
- **Idle**: Wait for calls, navigation events, messages and the charger being connected
- **IncomingCall**: Vibrate periodically until the call is answered or rejected. Navigation
  events are dropped meanwhile, since they would be stale after the call
- **Message**: A short vibration
- **Charging**: A very short vibration
- **TurnLeft**: Two short buzzes, for left turns of all kinds (sharp, slight, fork, ...)
- **TurnRight**: Three short buzzes, for right turns of all kinds
- **DestinationReached**: One long and one short buzz

The navigation buzzes are medium when near the turn, and high when at it. Other turns (e.g.,
straight ahead) don't vibrate.
