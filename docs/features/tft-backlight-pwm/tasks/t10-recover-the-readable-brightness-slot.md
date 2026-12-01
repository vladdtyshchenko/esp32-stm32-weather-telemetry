---
id: "T10"
title: "Recover the readable brightness slot"
layer: "infra"
deps: ["T3"]
acs: ["AC-06"]
files_hint: ["firmware/stm32-hub/app/brightness_store.cpp", "firmware/stm32-hub/app/sd_logger_task.cpp", "test/brightness_store_test.cpp"]
status: "done"
step: "COMMIT"
---

# T10 — Recover the readable brightness slot

Restore recovers either surviving slot while save still requires both slots to be readable.
