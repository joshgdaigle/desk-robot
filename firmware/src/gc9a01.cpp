#include "gc9a01.h"

#if DISPLAY_ROUND_EYES

#include <driver/gpio.h>

// The transaction's `user` field carries the DC level: 0 = command, 1 = data. Set just before each transfer.
static void IRAM_ATTR setDc(spi_transaction_t* t) {
  gpio_set_level(static_cast<gpio_num_t>(reinterpret_cast<intptr_t>(t->user) >> 1),
                 reinterpret_cast<intptr_t>(t->user) & 1);
}
static void* dcUser(int pin, int level) { return reinterpret_cast<void*>(static_cast<intptr_t>(pin << 1 | level)); }

static const size_t MAX_CHUNK = 240 * 24 * 2;   // bytes per DMA transfer: 24 rows of a panel

bool Gc9a01::begin(int sck, int mosi, int dc, int csLeft, int csRight, int hz) {
  dc_ = dc;
  gpio_reset_pin(static_cast<gpio_num_t>(dc));
  gpio_set_direction(static_cast<gpio_num_t>(dc), GPIO_MODE_OUTPUT);

  spi_bus_config_t bus = {};
  bus.mosi_io_num = mosi;
  bus.miso_io_num = -1;
  bus.sclk_io_num = sck;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = MAX_CHUNK;
  if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;
  // Weakest drive that still gives clean pixels (EYES_DRIVE, board header) on the fast lines: less 2.4 GHz energy next to the antenna (docs/eyes/architecture.md, Radio).
  gpio_set_drive_capability(static_cast<gpio_num_t>(sck), static_cast<gpio_drive_cap_t>(EYES_DRIVE));
  gpio_set_drive_capability(static_cast<gpio_num_t>(mosi), static_cast<gpio_drive_cap_t>(EYES_DRIVE));

  const int cs[PANELS] = {csLeft, csRight};
  for (int p = 0; p < PANELS; ++p) {
    spi_device_interface_config_t d = {};
    d.clock_speed_hz = hz;
    d.mode = 0;
    d.spics_io_num = cs[p];
    d.queue_size = 8;
    d.flags = SPI_DEVICE_HALFDUPLEX | SPI_DEVICE_NO_DUMMY;   // write-only: no read timing limits
    d.pre_cb = setDc;
    if (spi_bus_add_device(SPI2_HOST, &d, &dev_[p]) != ESP_OK) return false;
  }
  for (int p = 0; p < PANELS; ++p) initPanel(p);
  ok_ = true;
  return true;
}

void Gc9a01::command(int panel, uint8_t cmd, const uint8_t* data, size_t n) {
  spi_transaction_t t = {};
  t.length = 8;
  t.tx_data[0] = cmd;
  t.flags = SPI_TRANS_USE_TXDATA;
  t.user = dcUser(dc_, 0);
  spi_device_polling_transmit(dev_[panel], &t);
  if (n == 0) return;
  spi_transaction_t d = {};
  d.length = n * 8;
  if (n <= 4) {
    d.flags = SPI_TRANS_USE_TXDATA;
    memcpy(d.tx_data, data, n);
  } else {
    d.tx_buffer = data;
  }
  d.user = dcUser(dc_, 1);
  spi_device_polling_transmit(dev_[panel], &d);
}

// The GC9A01 start-up sequence, from LovyanGFX's Panel_GC9A01 (lovyan03/LovyanGFX, FreeBSD licence): count, then
// that many bytes. 0xFF, 0xFF ends it.
static const uint8_t INIT[] = {
    0xEF, 0, 0xEB, 1, 0x14, 0xFE, 0, 0xEF, 0, 0xEB, 1, 0x14,
    0x84, 1, 0x40, 0x85, 1, 0xFF, 0x86, 1, 0xFF, 0x87, 1, 0xFF, 0x8E, 1, 0xFF, 0x8F, 1, 0xFF,
    0x88, 1, 0x0A, 0x89, 1, 0x21, 0x8A, 1, 0x00, 0x8B, 1, 0x80, 0x8C, 1, 0x01, 0x8D, 1, 0x01,
    0xB6, 2, 0x00, 0x20,
    0x90, 4, 0x08, 0x08, 0x08, 0x08,
    0xBD, 1, 0x06, 0xBC, 1, 0x00,
    0xFF, 3, 0x60, 0x01, 0x04,
    0xC3, 1, 0x13, 0xC4, 1, 0x13, 0xC9, 1, 0x22, 0xBE, 1, 0x11,
    0xE1, 2, 0x10, 0x0E,
    0xDF, 3, 0x21, 0x0C, 0x02,
    0xF0, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,
    0xF1, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,
    0xF2, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,
    0xF3, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,
    0xED, 2, 0x1B, 0x0B,
    0xAE, 1, 0x77, 0xCD, 1, 0x63,
    0x70, 9, 0x07, 0x07, 0x04, 0x0E, 0x0F, 0x09, 0x07, 0x08, 0x03,
    0xE8, 1, 0x34,
    0x62, 12, 0x18, 0x0D, 0x71, 0xED, 0x70, 0x70, 0x18, 0x0F, 0x71, 0xEF, 0x70, 0x70,
    0x63, 12, 0x18, 0x11, 0x71, 0xF1, 0x70, 0x70, 0x18, 0x13, 0x71, 0xF3, 0x70, 0x70,
    0x64, 7, 0x28, 0x29, 0xF1, 0x01, 0xF1, 0x00, 0x07,
    0x66, 10, 0x3C, 0x00, 0xCD, 0x67, 0x45, 0x45, 0x10, 0x00, 0x00, 0x00,
    0x67, 10, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x01, 0x54, 0x10, 0x32, 0x98,
    0x74, 7, 0x10, 0x68, 0x80, 0x00, 0x00, 0x4E, 0x00,
    0x98, 2, 0x3E, 0x07,
    0x35, 1, 0x00,
    0xFF, 0xFF,
};

void Gc9a01::initPanel(int p) {
  command(p, 0x01);   // software reset (RST is on the board's EN: it only resets with the whole board)
  delay(120);
  for (size_t i = 0; !(INIT[i] == 0xFF && INIT[i + 1] == 0xFF);) {
    uint8_t cmd = INIT[i], n = INIT[i + 1];
    command(p, cmd, &INIT[i + 2], n);
    i += 2 + n;
  }
  const uint8_t colmod = 0x55;   // 16-bit pixels
  command(p, 0x3A, &colmod, 1);
  const uint8_t madctl = GC9A01_MADCTL;
  command(p, 0x36, &madctl, 1);
  command(p, GC9A01_INVERT ? 0x21 : 0x20);   // these IPS panels want inversion on
  command(p, 0x11);   // sleep out
  delay(120);
  command(p, 0x29);   // display on
}

void Gc9a01::window(int p, int x0, int y0, int x1, int y1) {
  wait();
  const uint8_t ca[4] = {static_cast<uint8_t>(x0 >> 8), static_cast<uint8_t>(x0), static_cast<uint8_t>(x1 >> 8),
                         static_cast<uint8_t>(x1)};
  const uint8_t ra[4] = {static_cast<uint8_t>(y0 >> 8), static_cast<uint8_t>(y0), static_cast<uint8_t>(y1 >> 8),
                         static_cast<uint8_t>(y1)};
  command(p, 0x2A, ca, 4);
  command(p, 0x2B, ra, 4);
  command(p, 0x2C);
}

void Gc9a01::push(int p, const uint16_t* px, size_t n) {
  static spi_transaction_t trans[PANELS][8];
  static int next[PANELS] = {};
  const uint8_t* bytes = reinterpret_cast<const uint8_t*>(px);
  size_t left = n * 2;
  while (left > 0) {
    if (pending_[p] == 8) {   // queue full: take one back
      spi_transaction_t* done;
      spi_device_get_trans_result(dev_[p], &done, portMAX_DELAY);
      --pending_[p];
    }
    size_t chunk = left < MAX_CHUNK ? left : MAX_CHUNK;
    spi_transaction_t& t = trans[p][next[p]];
    next[p] = (next[p] + 1) % 8;
    t = {};
    t.length = chunk * 8;
    t.tx_buffer = bytes;
    t.user = dcUser(dc_, 1);
    spi_device_queue_trans(dev_[p], &t, portMAX_DELAY);
    ++pending_[p];
    bytes += chunk;
    left -= chunk;
  }
}

void Gc9a01::wait() {
  for (int p = 0; p < PANELS; ++p) {
    while (pending_[p] > 0) {
      spi_transaction_t* done;
      spi_device_get_trans_result(dev_[p], &done, portMAX_DELAY);
      --pending_[p];
    }
  }
}

void Gc9a01::waitPending(int p, int n) {
  while (pending_[p] > n) {
    spi_transaction_t* done;
    spi_device_get_trans_result(dev_[p], &done, portMAX_DELAY);
    --pending_[p];
  }
}

void Gc9a01::fill(int p, uint16_t color) {
  static uint16_t* line = nullptr;
  static const int ROWS = 24;
  if (line == nullptr) line = static_cast<uint16_t*>(heap_caps_malloc(W * ROWS * 2, MALLOC_CAP_DMA));
  if (line == nullptr) return;
  wait();
  for (int i = 0; i < W * ROWS; ++i) line[i] = color;
  window(p, 0, 0, W - 1, H - 1);
  for (int y = 0; y < H; y += ROWS) push(p, line, W * ROWS);
  wait();
}

void Gc9a01::power(int p, bool on) {
  wait();
  if (on) {
    command(p, 0x11);   // sleep out: 120 ms before the next command
    delay(120);
    command(p, 0x29);
  } else {
    command(p, 0x28);
    command(p, 0x10);
  }
}

#endif  // DISPLAY_ROUND_EYES
