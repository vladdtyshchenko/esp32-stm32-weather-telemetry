#pragma once

#include <cstdio>

// Hundredths as a decimal string: -1234 becomes "-12.34". Both the UART line
// in radio_rx_task and the CSV row in sd_logger_task need this, and the packet
// carries temperatures in exactly this form (`temp_c_x100`).
//
// It lives in one place because the trap is easy to walk into twice. Dividing
// a negative by 100 truncates toward zero and leaves a negative remainder, so
// "%d.%02d" renders -1234 as "-12.-34"; and taking the magnitude first without
// keeping the sign renders -50 as "0.50", the minus lost along with the
// integer part. Hence the sign carried on its own. %f is no alternative
// either: float support in newlib's printf has to be linked in deliberately
// and costs kilobytes for one field.
//
// The display formats to tenths at a fixed width instead, for reasons of panel
// space that have nothing to do with the packet, so it keeps its own.
inline void formatHundredths(char* out, size_t n, int hundredths) {
    const char* sign = (hundredths < 0) ? "-" : "";
    const unsigned magnitude =
        static_cast<unsigned>(hundredths < 0 ? -hundredths : hundredths);

    snprintf(out, n, "%s%u.%02u", sign, magnitude / 100, magnitude % 100);
}

// Widest result an int16_t can produce ("-327.68") plus its terminator.
constexpr size_t kHundredthsChars = 8;
