# TFT backlight PWM

Press and release the NUCLEO USER button to cycle TFT brightness through 100%, 50%, and 20%. The hub restores the last valid saved preset from microSD at startup. When no valid preset is available by the one-second deadline, the hub starts at 100%.

TIM1 drives the backlight while the firmware continues to receive and display telemetry. Brightness changes take effect immediately, and the SD logger saves them separately from the ten-second telemetry capture schedule. Interrupted saves use alternating records so a readable prior preset can be recovered. [Specification](spec.md) · [PA8 and TIM1 PWM](adr/0001-drive-pa8-with-tim1-pwm.md) · [Snapshot scheduling](adr/0002-isolate-snapshot-scheduling-from-card-io.md) · [Alternating brightness records](adr/0003-persist-brightness-in-alternating-slots.md)

Flash the STM32 hub firmware to enable the feature. It requires no migration or feature flag. The firmware creates `BKLIGHT.BIN` on the first save and keeps the existing telemetry CSV layout. To roll back, reflash the prior hub firmware and leave the settings file on the card.

[Board qualification for AC-01 through AC-07](board-acceptance.md) · [Review record](./_review/review-2026-12-01.md)
