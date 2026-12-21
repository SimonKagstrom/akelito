# State machine for accelerometer handling


```mermaid
stateDiagram-v2
    [*] --> ResetSteps
    
    ResetSteps --> MeasureSteps

    MeasureSteps --> ResetSteps : The clock turned to midnight
    MeasureSteps --> NightMode : night_mode enabled

    NightMode --> MeasureSteps : night_mode disabled
```

## States
- **ResetSteps**: Step count = 0
- **MeasureSteps**: Configure at 12.5Hz rate, streaming mode, watermark and face-up interrupts.
  `MSG::turned_face_up` is sent when the watch is turned to face up
- **NightMode**: Configure at 3.125Hz rate, motion detection interrupt. On an interrupt
  night mode will be left
