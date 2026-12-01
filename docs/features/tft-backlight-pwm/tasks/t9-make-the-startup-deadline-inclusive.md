---
id: "T9"
title: "Make the startup deadline inclusive"
layer: "wiring"
deps: ["T5"]
acs: ["AC-03", "AC-04"]
files_hint: ["firmware/stm32-hub/app/startup_brightness.cpp", "test/startup_brightness_test.cpp"]
status: "done"
step: "COMMIT"
---

# T9 — Make the startup deadline inclusive

Both event orders at tick 1000 preserve the on-time preset. Later publications cannot replace fallback.
