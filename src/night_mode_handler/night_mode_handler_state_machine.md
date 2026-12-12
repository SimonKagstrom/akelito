# State machine for night mode

Night time is 21:00 to 06:00 local time, and only when the time is known. In `NightSleep`,
`AS::night_mode` is set and Bluetooth is disabled. It's left only on motion, also after 06:00,
so a watch on the bench sleeps until it's picked up.

```mermaid
stateDiagram-v2
    [*] --> Day

    Day --> Night : night time

    Night --> Day : day time
    Night --> NightMotion : motion is detected

    NightMotion --> Night : still again
    NightMotion --> Day : day time

    Night --> NightSleep : still for 5 minutes

    NightSleep --> Night : motion, night time
    NightSleep --> Day : motion, day time
```

## States
- **Day**: Wait for night time
- **Night**: Still at night time. Wait until it's been still (`AS::in_motion` false) for 5
  minutes
- **NightMotion**: Moving at night time. Wait until it's still again
- **NightSleep**: Set `AS::night_mode` and disable Bluetooth until motion is detected
