#include "eyes_u8x8.h"

#if DISPLAY_ROUND_EYES

EyesDisplayHooks eyesDisplayHooks;

// What U8g2 needs to know about the "screen": the SSD1309's 128x64 geometry. The timing fields are unused (no bus).
static const u8x8_display_info_t EYES_INFO = {
    /* chip_enable_level = */ 0,
    /* chip_disable_level = */ 1,
    /* post_chip_enable_wait_ns = */ 0,
    /* pre_chip_disable_wait_ns = */ 0,
    /* reset_pulse_width_ms = */ 0,
    /* post_reset_wait_ms = */ 0,
    /* sda_setup_time_ns = */ 0,
    /* sck_pulse_width_ns = */ 0,
    /* sck_clock_hz = */ 0,
    /* spi_mode = */ 0,
    /* i2c_bus_clock_100kHz = */ 4,
    /* data_setup_time_ns = */ 0,
    /* write_pulse_width_ns = */ 0,
    /* tile_width = */ 16,
    /* tile_height = */ 8,
    /* default_x_offset = */ 0,
    /* flipmode_x_offset = */ 0,
    /* pixel_width = */ 128,
    /* pixel_height = */ 64,
};

uint8_t eyesDisplayCb(u8x8_t* u8x8, uint8_t msg, uint8_t arg, void* ptr) {
  switch (msg) {
    case U8X8_MSG_DISPLAY_SETUP_MEMORY:
      u8x8_d_helper_display_setup_memory(u8x8, &EYES_INFO);
      break;
    case U8X8_MSG_DISPLAY_SET_CONTRAST:
      if (eyesDisplayHooks.contrast) eyesDisplayHooks.contrast(arg);
      break;
    case U8X8_MSG_DISPLAY_SET_POWER_SAVE:
      if (eyesDisplayHooks.power) eyesDisplayHooks.power(arg == 0);
      break;
    case U8X8_MSG_DISPLAY_REFRESH:
      // u8g2_t starts with its u8x8_t, so this is the U8g2 the frame was drawn in.
      if (eyesDisplayHooks.frame) eyesDisplayHooks.frame(u8g2_GetBufferPtr(reinterpret_cast<u8g2_t*>(u8x8)));
      break;
    default:   // INIT, FLIP_MODE, DRAW_TILE: nothing to do (the frame is read whole at REFRESH)
      break;
  }
  return 1;
}

#endif  // DISPLAY_ROUND_EYES
