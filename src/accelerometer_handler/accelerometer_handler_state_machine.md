# State machine for accelerometer handling


```mermaid
stateDiagram-v2
    [*] --> MeasureSteps

    MeasureSteps --> NightMode : night_mode enabled

    NightMode --> MeasureSteps : night_mode disabled
```

## States
- **MeasureSteps**: Configure at 12.5Hz rate, streaming mode, watermark interrupts
- **NightMode**: Configure at 3.125Hz rate, motion detection interrupt. On an interrupt
  night mode will be left
  