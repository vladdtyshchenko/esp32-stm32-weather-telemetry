#pragma once

#include "font5x7.h"
#include "gpio_pin.h"
#include "main.h"

namespace st7735 {

// RGB565 — the pixel format selected via COLMOD (0x3A = 0x05), chosen over the
// RGB444/RGB666 the controller also offers: 2 bytes per pixel pack cleanly and
// 65K colours are ample for flat UI fills and text.
// The 5-6-5 split is fixed by the standard, not by us: green gets the extra
// bit because it carries ~70% of perceived luminance. Low bits of each channel
// are discarded.
// Free function rather than a class member so the palette below can call it:
// a constexpr member is not usable in a constant expression until its own
// class is complete.
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3);
}

}  // namespace st7735

class St7735Display {
public:

    // Visible panel size. Callers lay out their UI against these, so the
    // geometry lives with the driver rather than being repeated upstream.
    static constexpr int16_t kWidth  = 128;
    static constexpr int16_t kHeight = 160;

    // ASCII has no degree sign, so the font repurposes 0x7F for one. Re-exported
    // here purely so callers can write it beside the palette constants without
    // reaching into the glyph table; the code point itself is defined in
    // font5x7.h, and this alias cannot drift from it.
    static constexpr char kDegree = st7735::font::kDegree;

    // Base palette. Semantic colours (link OK / stale) belong to the UI layer,
    // not here — the driver knows nothing about what it is drawing. Callers
    // needing anything else build it with st7735::rgb565().
    static constexpr uint16_t kBlack = st7735::rgb565(0, 0, 0);
    static constexpr uint16_t kWhite = st7735::rgb565(255, 255, 255);
    static constexpr uint16_t kRed   = st7735::rgb565(255, 0, 0);
    static constexpr uint16_t kGreen = st7735::rgb565(0, 255, 0);
    static constexpr uint16_t kBlue  = st7735::rgb565(0, 0, 255);

    // Largest supported text scale. Enforced by drawText(), which returns
    // without drawing anything above it: the per-row glyph buffer is sized
    // from this constant, so raising it costs stack in the caller's task.
    static constexpr uint8_t kMaxScale = 4;

    // All four control lines are plain software-driven outputs. The SPI handle
    // is expected to be Transmit Only Master — the panel is never read back.
    St7735Display(SPI_HandleTypeDef* hspi,
                  GpioPin cs, GpioPin dc, GpioPin rst, GpioPin bl);

    // Hardware reset, then the ST7735S power-on sequence (SWRESET, SLPOUT,
    // MADCTL, COLMOD=RGB565, NORON, DISPON). Clears the screen and only then
    // turns the backlight on, so random GRAM content is never visible.
    // Returns false only on SPI transmit errors: the bus is write-only here,
    // so unlike Nrf24Receiver::init() this cannot verify the chip is present.
    // Best-effort — a failed step does not abort the rest of the sequence, so
    // a display that comes up half-configured is still visibly wrong rather
    // than blank, which is easier to diagnose.
    // Blocks for ~545 ms: 510 ms of datasheet-mandated waits (121 ms of reset
    // settling plus 390 ms across the init table) and one full-screen clear.
    // See the note on HAL_Delay in the implementation before calling this
    // from a task.
    bool init();

    // Fills the whole panel. Kept separate from fillRect() because clearing
    // before a redraw is the common case.
    void fillScreen(uint16_t color);

    // Fills a rectangle in RGB565. Coordinates are panel-relative
    // (0,0 = top left); GRAM offsets are applied in setAddressWindow().
    void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);

    // Draws a NUL-terminated ASCII string with the 5x7 bitmap font. Paints
    // background as well as foreground, so a redraw needs no separate clear —
    // but only within the cells it draws. A shorter string over a longer one
    // leaves the tail of the old one on screen, so callers rendering variable
    // values must pad them to a fixed width.
    // Glyphs that do not fit the panel are skipped whole; scale above
    // kMaxScale, or of zero, draws nothing at all.
    // scale multiplies both axes (each font pixel becomes a scale x scale
    // block), which is how the spec's "large font" values are rendered
    // without carrying a second font in flash.
    void drawText(int16_t x, int16_t y, const char* s,
                  uint16_t fg, uint16_t bg, uint8_t scale = 1);

    // Backlight on/off. Drives Q1 on the module (active high). Independent of
    // the panel, so it works even if the init sequence failed — which makes it
    // the first thing to check when the screen stays dark.
    void setBacklight(bool on);

private:
    // Where the visible panel starts inside the controller's 132x162 frame
    // memory. Zero when the module strapped GM[1:0] = 11 (128x160 mode);
    // 2 / 1 when it strapped 00 and the panel sits centred in the full frame.
    // GM cannot be read back over SPI, so this is determined once on hardware
    // (a 1 px border either fits exactly or is clipped) and fixed here.
    static constexpr uint8_t kColOffset = 0;
    static constexpr uint8_t kRowOffset = 0;

    SPI_HandleTypeDef* hspi_;
    GpioPin cs_;
    GpioPin dc_;
    GpioPin rst_;
    GpioPin bl_;

    // Sends one command byte with DC low.
    HAL_StatusTypeDef writeCommand(uint8_t cmd);

    // Sends n bytes with DC high — command parameters or pixel data. Returns a
    // status like writeCommand(): a lost parameter byte (COLMOD's 0x05, say)
    // breaks the panel exactly as thoroughly as a lost command byte would.
    HAL_StatusTypeDef writeData(const uint8_t* buf, size_t n);

    // Sets the CASET/RASET write window and leaves the chip in RAMWR, so the
    // caller can stream pixels straight after. The only place that adds the
    // GRAM offsets: the 128x160 panel may sit inside the 132x162 frame memory
    // depending on how the module strapped the GM[1:0] pins, and those pins
    // cannot be read back over SPI.
    void setAddressWindow(int16_t x0, int16_t y0, int16_t x1, int16_t y1);

    // CS is held low for a whole logical operation (an init sequence, one
    // rectangle fill, one glyph) rather than toggled per byte. Raising it
    // between RAMWR and the pixel stream lands in the datasheet's transfer
    // break/recovery rules (§9.5) — territory not worth entering when the
    // driver owns SPI2 alone and nothing else needs the bus.
    void select();
    void deselect();
};
