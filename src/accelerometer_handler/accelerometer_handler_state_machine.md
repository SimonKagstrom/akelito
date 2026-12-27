# State machine for accelerometer handling


```mermaid
stateDiagram-v2
    [*] --> ResetSteps
    
    ResetSteps --> MeasureSteps

    MeasureSteps --> ResetSteps : The clock turned to midnight
    MeasureSteps --> StandbyMode : standby_mode enabled

    StandbyMode --> MeasureSteps : standby_mode disabled
```

## States
- **ResetSteps**: Steps since midnight = 0. The total step count is kept
- **MeasureSteps**: Configure at 12.5Hz rate, streaming mode, watermark and face-up interrupts.
  `MSG::turned_face_up` is sent when the watch is turned to face up
- **StandbyMode**: Configure at 3.125Hz rate, motion detection interrupt. On an interrupt
  standby mode will be left
