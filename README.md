# OSEK-Style Preemptive Kernel for the FRDM-MCXN947

A small real-time kernel written from scratch for the NXP FRDM-MCXN947 (ARM Cortex-M33), modelled on OSEK/VDX. Tasks have a fixed priority and their own stack, the highest-priority ready task always runs, and the kernel switches context from the SysTick exception. On top of the task services (`ActivateTask`, `TerminateTask`, `ChainTask`) it provides delays, events, resources with a priority ceiling, and message queues.

**Hardware:** NXP FRDM-MCXN947 (ARM Cortex-M33)  
**Kernel:** `OSEK.c`, `osek_event.c`, `osek_queue.c`  
**Demos:** events and resources (default), software UART to PWM, queue to DAC  
**Build system:** CMake, MCUXpresso SDK

---

## How the Kernel Works

- **Tasks.** `OSEK_CreateTask()` takes a task control block and a stack from two static pools (`MAX_TASKS` = 10 tasks, `STACK_SIZE` = 512 words each) and appends the task to a linked list. A task created with auto-start is `READY`; otherwise it is `SUSPENDED`.
- **Scheduler.** `OSEK_Scheduler()` walks the list and picks the ready task with the highest priority (a higher number is a higher priority). It requests a switch when that priority is above the priority of the running task, or when the running task has terminated or is waiting. Tasks of equal priority do not preempt each other.
- **Context switch.** The switch happens in `SysTick_Handler`. Kernel services called from a task or from an interrupt do not switch themselves: they set the SysTick pending bit, and the handler runs when no other interrupt is active, because SysTick has the lowest interrupt priority. The handler only counts a tick when the timer really expired.
- **Time.** `OSEK_Init(tick_rate_hz)` configures SysTick. `OSEK_TaskDelay(ticks)` puts the running task in `WAITING` until that number of ticks has passed.
- **First start.** A new task's stack is prepared with the frame an exception would have left there, so the first switch to it is an ordinary exception return. Its return address is `OSEK_TerminateTask`, so a task function that returns is terminated.

### Task States

```mermaid
stateDiagram-v2
    [*] --> SUSPENDED: Created<br/>autostart=false
    [*] --> READY: Created<br/>autostart=true

    SUSPENDED --> READY: ActivateTask()<br/>ChainTask()
    READY --> RUNNING: Scheduler<br/>selects task
    RUNNING --> READY: Preempted by a<br/>higher-priority task
    RUNNING --> WAITING: TaskDelay()<br/>WaitEvent()
    WAITING --> READY: Delay elapsed<br/>SetEvent()
    RUNNING --> SUSPENDED: TerminateTask()<br/>ChainTask()
```

### Context Switch

On exception entry the processor has already pushed `r0`–`r3`, `r12`, `lr`, `pc` and `xPSR` on the stack of the running task. The handler adds the remaining registers, stores the stack pointer in the task control block and loads the stack pointer of the next task:

```c
__attribute__((naked)) void SysTick_Handler(void) {
    __asm volatile (
        "push {r3-r11, lr} \n"         // rest of the context of the running task
        ...
        "bl OSEK_SysTick_Update \n"    // count the tick, run the scheduler
        ...
        "str sp, [r1] \n"              // save the stack pointer in the running task
        "str r3, [r0] \n"              // the next task becomes the running task
        "ldr sp, [r3] \n"              // load its stack pointer
        ...
        "pop {r3-r11, lr} \n"          // restore its registers
        "bx lr \n"                     // exception return pops the rest
    );
}
```

The stack pointer is the first field of `OSEK_Task_t`, so the handler reaches it through the task pointer without an offset.

---

## API

### Tasks and time (`OSEK.h`)

| Function | Description |
|----------|-------------|
| `OSEK_CreateTask(entry, priority, autostart)` | Creates a task and returns its handle, or `NULL` when the pool is full |
| `OSEK_Init(tick_rate_hz)` | Starts the tick and the scheduler; the highest-priority ready task runs |
| `OSEK_ActivateTask(task)` | Makes a task `READY`; a suspended task starts from its beginning. Can be called from an interrupt |
| `OSEK_TerminateTask()` | Ends the running task |
| `OSEK_ChainTask(task)` | Ends the running task and activates another one |
| `OSEK_TaskDelay(ticks)` | Blocks the running task for a number of ticks |
| `OSEK_GetCurrentTask()` | Returns the handle of the running task |

### Events and resources (`osek_event.h`)

| Function | Description |
|----------|-------------|
| `OSEK_SetEvent(task, mask)` | Posts event bits to a task and wakes it if it waits for one of them. Can be called from an interrupt |
| `OSEK_WaitEvent(mask)` | Blocks the running task until one of the bits is set; returns at once if one already is |
| `OSEK_GetEvent(task, &mask)` | Reads the event bits of a task |
| `OSEK_ClearEvent(mask)` | Clears event bits of the running task |
| `OSEK_GetResource(&res)` | Takes a resource and raises the task to the ceiling priority of the resource; returns `OSEK_RESOURCE_OCCUPIED` if it is taken |
| `OSEK_ReleaseResource(&res)` | Gives the resource back and restores the priority of the task |

### Queues (`osek_queue.h`)

| Function | Description |
|----------|-------------|
| `OSEK_Init_Queue(id, capacity, item_size, tasks, n)` | Creates a queue of fixed-size items, with an optional list of tasks that may use it |
| `OSEK_QueueSend(queue, &item)` | Copies an item in; returns `OSEK_QUEUE_FULL` when there is no room. Can be called from an interrupt |
| `OSEK_QueueReceive(queue, &item)` | Copies the oldest item out; returns `OSEK_QUEUE_EMPTY` when there is none |
| `OSEK_QueueCount(queue)`, `OSEK_QueueSpacesAvailable(queue)` | Items stored and free slots |

```c
static void task_idle(void)     { while (1) { __WFI(); } }

static void task_consumer(void)
{
    while (1) {
        OSEK_WaitEvent(EVT_SENSOR_READY);
        OSEK_ClearEvent(EVT_SENSOR_READY);
        /* handle the event */
    }
}

int main(void)
{
    BOARD_InitHardware();

    OSEK_CreateTask(task_idle, 0, true);                     // always ready
    task_consumer_ptr = OSEK_CreateTask(task_consumer, 1, true);

    OSEK_Init(1000U);                                        // 1 kHz tick
    while (1) { }
}
```

An application needs a task that is always ready, such as the idle task above.

---

## Demos

| Demo | Kernel services | What it does |
|------|-----------------|--------------|
| **Events and resources** (default, `cmsis_button_toggle_led.c`) | events, resources, delays | A low-power timer interrupt at 2 Hz posts an event to a consumer task. A producer task updates a shared value every 500 ms. Both tasks take a resource around the shared value. The debug console shows each write and read. |
| **Software UART to PWM** (`examples/soft_uart_pwm`) | task activation from an interrupt, delays, seven tasks | Three software UART receivers at 9600 baud on P0_30, P0_29 and P0_28. A timer capture detects the start bit and activates a task, which arms a timer match to sample each bit at its centre. The received byte sets the duty cycle of a software PWM on P0_24, P0_25 and P0_26. |
| **Queue to DAC** (`examples/queue_dac`) | queue between an interrupt and a task, delays | A timer interrupt produces sine samples and sends them to a 10-item queue. A task receives them and writes them to DAC0 (P4_2). A second task changes the sample rate every 2 s (100 Hz, 1000 Hz, 5 Hz) to show a full and an empty queue. |

The file of the default demo keeps the name of the NXP SDK example the project was created from.

Each folder in `examples/` holds the files that differ from the default project: the application, its pin and clock setup and its build lists. To build an example, copy its folder over the project root and build as usual:

```bash
cp -r examples/soft_uart_pwm/. .
```

`git restore .` brings the default demo back.

---

## Limitations

- **Fixed pools.** Up to 10 tasks with a stack of 512 words (2 KB) each. Stack overflow is not detected.
- **No time slicing.** A task runs until it waits, terminates or a task of higher priority becomes ready. Tasks of equal priority do not take turns.
- **One activation at a time.** Activating a task that is already ready or running is not counted.
- **Privileged tasks on the main stack pointer.** There is no separation between tasks and kernel.
- **No floating-point context.** The switch saves the integer registers only, so tasks should not use floating point.
- **Blocking services are for tasks.** `OSEK_TaskDelay()` and `OSEK_WaitEvent()` must not be called from an interrupt.
- **Resources and queues do not block.** `OSEK_GetResource()`, `OSEK_QueueSend()` and `OSEK_QueueReceive()` return a status at once and the caller decides what to do.
- **Queue storage comes from `malloc()`** when the queue is created.
- **`OSEK_ChainTask()` to the running task itself is not supported.**

---

## Files

```
.
├── OSEK.c, OSEK.h                    # Kernel: tasks, scheduler, context switch, delays
├── osek_event.c, osek_event.h        # Events and resources
├── osek_queue.c, osek_queue.h        # Message queues
├── gpio_driver_mcxn947.c, .h         # GPIO driver
├── timer_driver_mcxn947.c, .h        # Low-power timer driver
├── cmsis_button_toggle_led.c         # Default demo: events and resources
├── examples/
│   ├── soft_uart_pwm/                # Software UART to PWM
│   └── queue_dac/                    # Queue to DAC (with its DAC driver)
├── button_toggle_led/                # CMSIS driver configuration
├── frdmmcxn947_cm33_core0/           # Board, pin and clock configuration
├── CMakeLists.txt, CMakePresets.json, prj.conf, Kconfig
└── __repo__/                         # Links to the MCUXpresso SDK versions used
```

## Building

The project was created with the **MCUXpresso extension for VS Code** (ARM GCC 14.2, CMake) against **MCUXpresso SDK 26.03**. Open the folder with the extension and select an installed SDK for the FRDM-MCXN947. The `debug` and `release` presets both build. `__repo__/` records the SDK manifest and core revisions the project was built with.

---

## References

- [NXP MCXN947 documentation](https://docs.nxp.com/bundle/UM12018/page/topics/related_documentation.html)
- [ARM Cortex-M33 instruction set](https://developer.arm.com/documentation/100235/0003/the-cortex-m33-instruction-set/cortex-m33-instructions)

---

## License

The kernel and the drivers written for it are released under the MIT License, see `LICENSE`. The files that come from the NXP MCUXpresso SDK (board files and the base of the demo applications) keep their BSD-3-Clause notices.

## Author

Diego Iván Sigala Sánchez  
**Created:** January 24, 2026
