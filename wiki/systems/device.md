---
type: system
status: current
updated: 2026-12-01
related: [gate.md, ../hardware.md]
---
# GPU device

`engine/gpu/device.h`, `engine/gpu/device.cpp`.

Devices without 64-bit shader integers and buffer addresses are not used. A device can
be chosen by name.

Creates a Vulkan 1.3 device without a display, and prefers a discrete GPU whatever
order the driver lists them in. One queue supports graphics and compute. Shaders
receive buffer addresses through push constants; there are no descriptors yet.

Validation is an explicit argument. Errors are counted, and destruction reports
whether the device's whole life was clean. A `Device` must not move while alive.

Budget and cost: startup only, not measured.
