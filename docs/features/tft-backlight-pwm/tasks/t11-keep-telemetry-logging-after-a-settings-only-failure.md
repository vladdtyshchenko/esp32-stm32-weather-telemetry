---
id: "T11"
title: "Keep telemetry logging after a settings-only failure"
layer: "app"
deps: ["T7", "T10"]
acs: ["AC-06", "AC-07"]
files_hint: ["firmware/stm32-hub/app/brightness_store.h", "firmware/stm32-hub/app/brightness_store.cpp", "firmware/stm32-hub/app/sd_logger_task.cpp", "test/brightness_store_test.cpp"]
status: "done"
step: "COMMIT"
---

# T11 — Keep telemetry logging after a settings-only failure

A cleanly closable short settings write leaves the active CSV open. A volume failure still triggers recovery.
