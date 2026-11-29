# Pro Partner Rack

One window with the Pro Partner Pack plug-ins in a chain. Each unit is shown as a collapsed strip
(main controls and meters); one unit at a time opens to its full interface. Units can be reordered
and bypassed (a bypassed unit keeps its latency, so nothing shifts).

The rack compiles the plug-ins' own sources (gravity/, vertex/) inside namespaces through
generated wrapper files (cmake/unit_wrapper.cpp.in), so every unit sounds exactly like the
standalone plug-in. Saved sessions store the order, bypass, open unit and each unit's own state.

Build: `cmake -S rack -B build -G Ninja && ninja -C build`.
Screenshots + state check: `-DRACK_SCREENSHOT_TOOL=ON`, then `RackScreenshot <out-dir>`.
