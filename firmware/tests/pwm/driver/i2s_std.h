#pragma once
#include <stddef.h>
#include <stdint.h>
using esp_err_t = int;
using i2s_chan_handle_t = void*;
enum {
  ESP_OK = 0,
  ESP_ERR_INVALID_SIZE = 1,
  ESP_ERR_INVALID_STATE = 2,
  ESP_ERR_NO_MEM = 3,
  ESP_ERR_TIMEOUT = 4,
  I2S_NUM_0 = 0,
  I2S_ROLE_MASTER = 1,
  I2S_DATA_BIT_WIDTH_32BIT = 32,
  I2S_SLOT_MODE_STEREO = 2,
  I2S_GPIO_UNUSED = -1
};
struct i2s_chan_config_t {
  int port, role;
  unsigned dma_desc_num, dma_frame_num;
  bool auto_clear_after_cb;
};
#define I2S_CHANNEL_DEFAULT_CONFIG(id, role) \
  { id, role, 0, 0, false }
struct i2s_std_config_t {
  struct {
    unsigned rate;
  } clk_cfg;
  struct {
    int bits, mode;
  } slot_cfg;
  struct {
    int mclk, bclk, ws, din, dout;
  } gpio_cfg;
};
#define I2S_STD_CLK_DEFAULT_CONFIG(r) \
  { r }
#define I2S_STD_MSB_SLOT_DEFAULT_CONFIG(b, m) \
  { b, m }
int i2s_new_channel(i2s_chan_config_t*, void**, void**);
int i2s_channel_init_std_mode(void*, i2s_std_config_t*);
int i2s_channel_enable(void*);
int i2s_channel_disable(void*);
int i2s_del_channel(void*);
int i2s_channel_write(void*, const void*, size_t, size_t*, unsigned);