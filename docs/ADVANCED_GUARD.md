# Advanced guard example (BT8.5)

`examples/advanced_guard.c` is a deterministic, engine-independent integration example. Two guards share one immutable definition and have separate application contexts and execution states. The example uses the public API only. It is not a performance benchmark or a complete combat simulation.

## Build and run

```sh
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug \
    -DBREEZE_BUILD_TESTS=ON -DBREEZE_BUILD_EXAMPLES=ON
cmake --build build/debug --parallel
./build/debug/examples/breeze_advanced_guard
ctest --test-dir build/debug -R example_advanced_guard --output-on-failure
```

The final line is `Advanced guard scenario passed`. Checks remain enabled in Release builds. The existing guard example remains unchanged.

## Tree

```text
ReactiveSelector
├── ReactiveSequence
│   ├── CriticalHealth
│   └── TimeoutTime(1)
│       └── Retreat
├── ReactiveSequence
│   ├── EnemyVisible
│   └── ReactiveSelector
│       ├── CooldownTime(5)
│       │   └── MemorySequence
│       │       ├── RandomChance(0.3)
│       │       ├── StartSpecialAttack
│       │       ├── WaitUntil(AnimationFinished)
│       │       └── CompleteSpecialAttack
│       └── MemorySequence
│           ├── NormalAttack
│           └── WaitTime(0.5)
├── ReactiveSequence
│   ├── HasRememberedLocation
│   └── TimeoutTime(8)
│       └── RepeatUntilFailure
│           └── SearchNextLocation
├── RepeatForever
│   └── MemorySequence
│       ├── TimeoutTime(2)
│       │   └── RetryUntilSuccess
│       │       └── FindPatrolPoint
│       ├── MoveToPatrolPoint
│       ├── WaitWhile(PathBlocked)
│       ├── RandomWaitTime(1, 3)
│       └── CompletePatrol
└── Idle
```

## Scenario and assertions

| Simulation time | Expected event |
| --- | --- |
| 0–2 | Two failed path attempts, timeout before a third attempt, idle fallback |
| 3–4 | Path succeeds, idle is cancelled, blocked route prevents patrol progress |
| 5–7 | Route opens; one random draw per guard; alpha completes its two-second wait while beta is still waiting for 2.5 seconds |
| 8–9 | Alpha selects a special attack, beta selects a normal attack; animation predicate and normal attack delay complete on the next evaluation |
| 10–11 | Alpha's cooldown blocks a new special attack; emergency retreat preempts combat |
| 12–13 | Retreat expires without another child evaluation; two search operations run |
| 13.5–14 | Combat resumes; completed cooldown survives preemption, and alpha is eligible at exactly t=14 |
| 15–17 | Interrupted special attack does not start a cooldown; search exhaustion maps failure to success; subsequent special attack can complete |
| 17.5 | Explicit instance abort clears the latest completed cooldown; alpha can start again immediately |

Every root result is checked. The example also checks callback activation/exit balance and retreat and idle cancellation counts. The application clock is explicitly advanced by the scenario; the providers use independent scripted samples rather than an actual PRNG so no probabilistic test can fail by chance. Standard behavior configurations and custom action identifiers are copied by the builder. The builder is destroyed before either instance is created.

The action callbacks model requests and completions using counters; they do not perform navigation, combat, or animation. In particular, interrupting WaitUntil does not automatically undo the earlier completed StartSpecialAttack action. A real animation system must define its own cancellation/resource ownership policy. The example demonstrates time-based decorators, not the tick-based Timeout and Cooldown variants (covered by their unit tests).

At shutdown both instances are explicitly aborted and destroyed before their shared tree. The example does not assume any particular state-region size on other architectures.
