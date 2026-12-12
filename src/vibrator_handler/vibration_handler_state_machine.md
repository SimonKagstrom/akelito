# State machine for vibrations

The vibration itself is run by `Vibration`, so `Message` and `Charging` only start it and
return to `Idle` directly.

```mermaid
stateDiagram-v2
    [*] --> Idle

    Idle --> IncomingCall
    Idle --> Message
    Idle --> Charging

    Charging --> Idle

    Message --> Idle

    IncomingCall --> Idle : Call answered/rejected
```

## States
- **Idle**: Wait for calls, messages and the charger being connected
- **IncomingCall**: Vibrate periodically until the call is answered or rejected
- **Message**: A short vibration
- **Charging**: A very short vibration
