# TFT backlight PWM board acceptance

Status: **Blocked pending a connected NUCLEO-F401RE, target microSD, and scope.** OpenOCD could not open an ST-LINK connection on the implementation host.

Record the firmware commit, board revision, target-card model and capacity, reset and power-cut setup, and trace and CSV locations with the run. Use a disposable card image containing an existing telemetry CSV. Restore the image between storage fault cases.

Probe PA8 and capture the startup epoch, brightness decision, and settings I/O milestones with a test trace or spare-pin markers. Use separate timing and fault-injection runs when halting the debugger would affect the timing. Use the on-board USER button on PC13. [ST NUCLEO-F401RE board schematic, sheet 3](https://www.st.com/resource/en/schematic_pack/mb1136-default-c03_schematic.pdf#page=3)

| Criterion | Run and expected evidence | Result |
|---|---|---|
| AC-01 | Start at 100%. Capture brief clicks, a bouncing press and release, a five-second hold, and a release after holding the button through startup. Verify 50%, 20%, then 100% on qualified releases. The startup-held release only arms the controller. Record PA8 duty and confirm continuous high at 100%. | Pending |
| AC-02 | Stream telemetry and observe dashboard refreshes and diagnostics with USER idle. PA8 retains the selected duty. | Pending |
| AC-03 | Save each of 20%, 50%, and 100%, then restart with the same card. Record the elapsed time from the HAL startup epoch to selection and first backlight output. For an on-time read, the first illuminated frame uses the saved duty. PA8 stays low until selection and frame preparation. | Pending |
| AC-04 | Boot with an absent card, unreadable card, missing file, unreadable file, and malformed file. Delay a valid restore result past the one-second deadline. Record selection at failure, rejection, or expiry, continued reception during the wait, and rendering and USER operation afterward. Confirm a late result leaves the 100% fallback in place. Exercise an on-time publication followed by a delayed resolver wake separately. With the NRF24 disconnected, verify that TFT startup and USER operation still work. | Pending |
| AC-05 | Seed a slot with a valid CRC and an unsupported brightness, with no other valid slot. Confirm 100% fallback. | Pending |
| AC-06 | Seed a durable preset. Inject a failed write, then exercise reset and power loss before replacement durability and after durability but before confirmation. Verify immediate PWM response before I/O completes and continued reception and rendering. Reboot with the same readable card and record both slots and the restored duty. Expect the prior preset before durability and the new preset after durability. Verify no automatic save retry and confirm a new click can submit a new save. | Pending |
| AC-07 | With a healthy card, click once a second across six ten-second capture intervals and inject a save stall across a capture deadline. Allow the queue to drain, compare scheduled timestamps with the original CSV layout, and verify each row appears exactly once in order. Record the longest healthy stall and queue occupancy against the eight-row capacity, then reboot to check the latest durable preset. In a separate outage run, fill the queue and record incoming drops, continued captures, and remount attempts on the ten-second grid. | Pending |

A healthy-card FIFO overrun fails qualification. Loss of the prior preset before durable replacement on an otherwise readable card fails qualification and requires revisiting the alternating-slot decision. [Alternating slots ADR](adr/0003-persist-brightness-in-alternating-slots.md)
