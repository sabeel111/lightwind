---
type: system
status: current
updated: 2026-12-01
related: [gate.md, device.md, ../plan.md, ../decisions/0009-platforms.md]
---
# Core: memory, handles and safety

## Memory (`src/core/memory.h`)

An arena is memory freed together. It reserves address space up front and commits in
64 KiB steps, so pointers stay valid as it grows. One thread owns an arena; a `Budget`
is an atomic hard cap that arenas on any thread share. Full means null, and a failed push
charges nothing. Rewinding poisons memory: 0xDD in debug, an error under AddressSanitizer.

## Handles (`src/core/handle.h`)

An index and a generation. Odd generations are live, so a zero handle is never valid. A
slot is retired when its generation wraps. Data stays in the caller's own arrays.

## Safety (`src/core/safety.h`)

`limits_for` derives limits from the machine: half of available RAM, three quarters of
VRAM, 60 fps, 60 s, CPU 95 C, GPU 85 C. These are defaults for unattended agent runs; zero
disables any of them, and a game on a strong machine is expected to lift the frame cap.

A watchdog thread samples every 50 ms, and sensors every second. It asks the program to
stop, then ends the process with exit code 3 after 2 s, even if the main thread hangs. It
measures the memory of the whole process, so drivers count too.

## Platform (`src/core/platform.h`)

The only operating system code. Linux is tested. Windows compiles and has never run.

## Command

`lightwind gpus` lists usable devices. `lightwind probe [--gpu NAME]` prints the machine
and its limits as JSON.

## Known gaps

- VRAM limit is computed but not enforced: there is no GPU allocator yet.
- Unknown sensors do not stop a run. Windows has no CPU sensor, and only NVIDIA GPUs
  report there.
- The watchdog cannot free a GPU that hangs; the driver must.
- On integrated GPUs, RAM and VRAM are the same memory and are counted twice.
- `probe` does not escape quotes in device names.

Budget and cost: not measured.
