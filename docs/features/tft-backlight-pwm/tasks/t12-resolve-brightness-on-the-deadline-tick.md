---
id: "T12"
title: "Resolve brightness on the deadline tick"
layer: "wiring"
deps: ["T9"]
acs: ["AC-03", "AC-04"]
files_hint: ["firmware/stm32-hub/app/startup_brightness.cpp", "firmware/stm32-hub/app/startup_brightness.h", "firmware/stm32-hub/app/app.cpp", "firmware/stm32-hub/Core/Src/main.c", "firmware/stm32-hub/Core/Src/freertos.c", "test/startup_brightness_test.cpp"]
status: "done"
step: "COMMIT"
---

# T12 — Resolve brightness on the deadline tick

A publication committed before expiry wins. With no publication, the HAL deadline tick selects fallback; later publication cannot replace it.
