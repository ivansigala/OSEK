# OSEK-Style Task Kernel for the FRDM-MCXN947

A small task kernel written from scratch for the NXP FRDM-MCXN947 (ARM Cortex-M33), modelled on the basic tasks of OSEK/VDX: tasks have a priority and a state, and are controlled with `ActivateTask`, `TerminateTask` and `ChainTask`. A demo with three tasks drives the board's RGB LED.

**Hardware:** NXP FRDM-MCXN947 (ARM Cortex-M33)  
**Kernel:** `OSEK.c`, `OSEK.h`  
**Demo:** `cmsis_button_toggle_led.c` (built on the NXP SDK example of the same name)  
**Build system:** CMake, MCUXpresso SDK

---

## How the Kernel Works

- **Task list.** `OSEK_CreateTask()` allocates an `OSEK_Task_t` (priority, state, entry function) and appends it to a doubly linked list, up to `MAX_TASKS` (10). A task created with auto-start is `READY`; otherwise it is `SUSPENDED`.
- **Scheduler.** `OSEK_Scheduler()` walks the list and picks the `READY` task with the highest priority (a higher number is a higher priority). If that priority is above the priority of the task that is running, the kernel marks the new task `RUNNING` and calls its function with the ARM `blx` instruction.
- **One stack, nested calls.** There is no context switch and no stack per task. A task that is started while another one is running executes as a nested call on the same stack, and when it returns the first task continues. A running task is therefore interrupted by a higher-priority task at the moment it activates it, and only then: nothing is scheduled from a timer or an interrupt.
- **Start and idle.** `OSEK_Init()` stores the stack pointer and the link register of `main()` and calls the scheduler. When the scheduler finds no `READY` task, it restores both and returns to `main()`.

### Task States

```mermaid
stateDiagram-v2
    [*] --> SUSPENDED: Created<br/>autostart=false
    [*] --> READY: Created<br/>autostart=true

    SUSPENDED --> READY: ActivateTask()
    READY --> RUNNING: Scheduler<br/>selects task
    RUNNING --> READY: ActivateTask()<br/>of another task
    RUNNING --> SUSPENDED: TerminateTask()<br/>ChainTask()
```

### Task Invocation

```c
// Load the function pointer and jump to it
__asm volatile (
    "ldr r3, =g_task_to_run_pf\n"
    "ldr r3, [r3]\n"
    "blx r3\n"              // the task returns here
);
```

---

## API

| Function | Description |
|----------|-------------|
| `OSEK_CreateTask(entry, priority, autostart)` | Creates a task and returns its handle |
| `OSEK_Init()` | Saves the context of `main()` and runs the scheduler |
| `OSEK_ActivateTask(task)` | Makes a task `READY` and runs the scheduler |
| `OSEK_TerminateTask()` | Suspends the running task and runs the scheduler |
| `OSEK_ChainTask(task)` | Suspends the running task, makes another one `READY` and runs the scheduler |

```c
task_a_ptr = OSEK_CreateTask(task_a, 1, true);   // Priority 1, auto-start
task_b_ptr = OSEK_CreateTask(task_b, 3, false);  // Priority 3, suspended
task_c_ptr = OSEK_CreateTask(task_c, 5, false);  // Priority 5, suspended

OSEK_Init();
```

---

## The Demo

| Task | Priority | Start | What it does |
|------|----------|-------|--------------|
| **Task A** | 1 (lowest) | Auto-start | Red LED on, activates Task B, terminates |
| **Task B** | 3 | Suspended | Red LED off, green LED on, chains to Task C |
| **Task C** | 5 (highest) | Suspended | Green LED off, blue LED on, terminates |

Because B and C have a higher priority than the task that starts them, each one runs inside the call that activates it:

```mermaid
sequenceDiagram
    participant Main as main()
    participant Sched as Scheduler
    participant TaskA as Task A
    participant TaskB as Task B
    participant TaskC as Task C

    Main->>Sched: OSEK_Init()
    Sched->>TaskA: call (priority 1, READY)
    TaskA->>TaskA: red LED on
    TaskA->>Sched: OSEK_ActivateTask(B)
    Sched->>TaskB: call (priority 3 > 1)
    TaskB->>TaskB: red LED off, green LED on
    TaskB->>Sched: OSEK_ChainTask(C)
    Sched->>TaskC: call (priority 5 > 3)
    TaskC->>TaskC: green LED off, blue LED on
    TaskC->>Sched: OSEK_TerminateTask()
    Sched-->>TaskC: no higher-priority task
    TaskC-->>TaskB: returns
    TaskB-->>TaskA: returns
    TaskA->>Sched: OSEK_TerminateTask()
    Sched-->>TaskA: returns
    TaskA-->>Main: returns
```

The LED goes red, then green, then blue, and stays blue. The serial console prints which task is running.

---

## Limitations

- **Single shared stack.** Tasks are nested calls on the stack of `main()`; the kernel saves no context per task. The `stack_ptr_pu32` field and the `WAITING` state are reserved and not used yet.
- **No preemption from interrupts.** Scheduling happens only inside the kernel calls. There is no system tick and no time slicing.
- **`TerminateTask()` and `ChainTask()` return to the caller** when no higher-priority task is ready, so they have to be the last statement of a task.
- **The running task is not tracked across nested calls.** When a nested task returns, the kernel still holds it as the running task. In the demo, the final `OSEK_TerminateTask()` of Task A therefore does not change the state of Task A.
- **Priorities start at 1.** A task with priority 0 is never selected.
- **Up to 10 tasks, allocated with `malloc()`.**
- **The button is not used.** The interrupt of the base example only sets a flag.

### Planned Improvements
- [ ] Preemptive scheduling from the SysTick interrupt
- [ ] A stack per task with a real context switch
- [ ] Semaphores and mutexes for task synchronization
- [ ] Events and interrupt handling for external devices

---

## Files

```
.
├── OSEK.c                        # Kernel: task list, scheduler, task calls
├── OSEK.h                        # Kernel types and API
├── cmsis_button_toggle_led.c     # Demo: three tasks and the RGB LED
├── button_toggle_led/            # CMSIS driver configuration
├── frdmmcxn947_cm33_core0/       # Board and device configuration
├── CMakeLists.txt, CMakePresets.json, prj.conf, Kconfig
└── __repo__/                     # Links to the MCUXpresso SDK versions used
```

## Building

The project was created with the **MCUXpresso extension for VS Code** (ARM GCC 14.2, CMake) against **MCUXpresso SDK 26.03**. Open the folder with the extension and select an installed SDK for the FRDM-MCXN947. `__repo__/` records the SDK manifest and core revisions the project was built with.

---

## References

- [NXP MCXN947 documentation](https://docs.nxp.com/bundle/UM12018/page/topics/related_documentation.html)
- [ARM Cortex-M33 instruction set](https://developer.arm.com/documentation/100235/0003/the-cortex-m33-instruction-set/cortex-m33-instructions)

---

## License

The kernel (`OSEK.c`, `OSEK.h`) is released under the MIT License, see `LICENSE`. The demo application and the board files come from the NXP MCUXpresso SDK and keep their BSD-3-Clause notices.

## Author

Diego Iván Sigala Sánchez  
**Created:** January 24, 2026
