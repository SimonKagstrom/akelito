# State machine for navigation

Follows the next turn from Gadgetbridge (`AS::navigation`), and sends `MSG::navigation_event`
when approaching it. All states go to `NavigationOff` when `AS::navigation::active` is false.

"New turn" means that the turn symbol changed, or that the distance jumped up by more than 20m
from the closest seen for the turn. The latter is the next turn after passing one, with the same
symbol (e.g., left, then left again). Distances only move the state forward, so GPS jitter around
the thresholds doesn't give repeated events.

```mermaid
stateDiagram-v2
    [*] --> NavigationOff

    NavigationOff --> Far : active

    Far --> Near : distance <= 50m
    Far --> At : distance <= 15m
    Far --> NavigationOff : not active

    Near --> Far : new turn
    Near --> At : distance <= 15m
    Near --> NavigationOff : not active

    At --> Far : new turn
    At --> NavigationOff : not active
```

## States
- **NavigationOff**: Wait for navigation to start
- **Far**: Send `kFar`, and wait until close to a turn. Turns without a symbol (e.g., off route)
  are never close
- **Near**: Send `kNear`, and wait until at the turn, or a new turn
- **At**: Send `kAt`, and wait for a new turn
