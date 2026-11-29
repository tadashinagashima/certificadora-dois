#pragma once

#include <atomic>
#include <driver/gpio.h>
#include <driver/i2s_std.h>
#include <esp_rom_gpio.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <soc/gpio_sig_map.h>
#include <soc/i2s_periph.h>
#include "board_config.h"
#include "SamplePlayer.h"
#include "PwmFrame.h"

namespace board {

// Only the worker touches I2S. The game loop posts the most recent cue.
class ArcadeSound {
 public:
  void begin() {
    if (worker_) return;
    gpio_reset_pin(pin);
    gpio_set_level(pin, 0);
    gpio_set_direction(pin, GPIO_MODE_OUTPUT);
    silence();
    if (xTaskCreatePinnedToCore(run, "audio", 4096, this, 2, &worker_, 0) != pdPASS)
      fault(ESP_ERR_NO_MEM);
  }

  void play(Cue cue) {
    if (cue != Cue::None && ready())
      xTaskNotify(worker_, static_cast<uint32_t>(cue), eSetValueWithOverwrite);
  }
  bool ready() const { return ready_.load(); }
  unsigned maxRenderUs() const { return maxRenderUs_.load(); }
  unsigned faults() const { return faults_.load(); }
  unsigned recoveries() const { return recoveries_.load(); }
  int lastError() const { return lastError_.load(); }

  // An explicit audition also allows one fresh start after a persistent fault.
  const char* audition() {
    static constexpr struct { Cue cue; const char* name; } list[] = {
      {Cue::Move,"lance"}, {Cue::Capture,"captura"}, {Cue::Castle,"roque"}, {Cue::EnPassant,"en passant"},
      {Cue::Promote,"promocao"}, {Cue::Check,"xeque"}, {Cue::Mate,"xeque-mate"},
      {Cue::Lesson,"licao concluida"}, {Cue::Finish,"fim de partida"}, {Cue::Prompt,"conferencia"},
      {Cue::Correct,"correcao"}
    };
    if (!worker_) begin();
    if (!worker_) return nullptr;
    const auto& choice = list[next_];
    next_ = (next_ + 1) % (sizeof(list) / sizeof(list[0]));
    xTaskNotify(worker_, manual | static_cast<uint32_t>(choice.cue), eSetValueWithOverwrite);
    return choice.name;
  }

 private:
  static constexpr auto pin = static_cast<gpio_num_t>(SPEAKER_PIN);
  static constexpr unsigned blockSamples = 48, buffers = 3;
  static constexpr uint32_t manual = 1u << 31;
  TaskHandle_t worker_ = nullptr;
  i2s_chan_handle_t tx_ = nullptr;
  bool running_ = false;
  std::atomic<bool> ready_{false};
  std::atomic<unsigned> maxRenderUs_{0}, faults_{0}, recoveries_{0};
  std::atomic<int> lastError_{ESP_OK};
  unsigned next_ = 0;
  static void run(void* context) { static_cast<ArcadeSound*>(context)->stream(); }

  // The output latch stays LOW even while the matrix selects the serializer.
  static void silence() {
    esp_rom_gpio_connect_out_signal(pin, SIG_GPIO_OUT_IDX, false, false);
  }
  void fault(esp_err_t error) {
    silence();
    ready_.store(false);
    ++faults_;
    lastError_.store(error);
  }

  esp_err_t configure() {
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channel.dma_desc_num = buffers;
    channel.dma_frame_num = blockSamples * pwm::periods;
    channel.auto_clear_after_cb = true;
    auto error = i2s_new_channel(&channel, &tx_, nullptr);
    if (error != ESP_OK) return error;
    i2s_std_config_t config{};
    config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SamplePlayer::sampleRate * pwm::periods);
    config.slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    // Only DOUT is routed, and only while playing. No external clock pins.
    config.gpio_cfg.mclk = config.gpio_cfg.bclk = config.gpio_cfg.ws =
        config.gpio_cfg.din = config.gpio_cfg.dout = I2S_GPIO_UNUSED;
    return i2s_channel_init_std_mode(tx_, &config);
  }

  esp_err_t stop() {
    silence();
    if (!running_) return ESP_OK;
    auto error = i2s_channel_disable(tx_);
    if (error == ESP_OK || error == ESP_ERR_INVALID_STATE) {
      running_ = false;
      return ESP_OK;
    }
    return error;
  }
  esp_err_t close() {
    auto error = stop();
    if (error == ESP_OK && tx_) {
      error = i2s_del_channel(tx_);
      if (error == ESP_OK) tx_ = nullptr;
    }
    return error;
  }

  bool open() {
    auto error = close();
    if (error == ESP_OK) error = configure();
    if (error != ESP_OK) {
      fault(error);
      auto cleanup = close();
      if (cleanup != ESP_OK) fault(cleanup);
      return false;
    }
    if (faults()) ++recoveries_;
    ready_.store(true);
    return true;
  }

  esp_err_t transmit(SamplePlayer& player) {
    if (!running_) {
      auto error = i2s_channel_enable(tx_);
      if (error != ESP_OK) return error;
      running_ = true;
      esp_rom_gpio_connect_out_signal(pin, i2s_periph_signal[I2S_NUM_0].data_out_sig, false, false);
    }
    uint8_t duty[blockSamples];
    uint32_t words[blockSamples * pwm::wordsPerSample];
    const auto start = esp_timer_get_time();
    player.render(duty, blockSamples);
    for (unsigned i = 0; i < blockSamples; ++i)
      pwm::encode(duty[i], words + i * pwm::wordsPerSample);
    const auto elapsed = static_cast<unsigned>(esp_timer_get_time() - start);
    if (elapsed > maxRenderUs_.load()) maxRenderUs_.store(elapsed);
    size_t written = 0;
    const auto error = i2s_channel_write(tx_, words, sizeof(words), &written, 25);
    if (error != ESP_OK) return error;
    return written == sizeof(words) ? ESP_OK : ESP_ERR_INVALID_SIZE;
  }

  void stream() {
    // One automatic restart per incident. A fully drained cue rearms it.
    bool retry = open();
    if (!retry) open();
    SamplePlayer player;
    unsigned drain = 0;
    for (;;) {
      uint32_t event = 0;
      if (xTaskNotifyWait(0, UINT32_MAX, &event, drain ? 0 : portMAX_DELAY) == pdTRUE) {
        if (!ready() && (!(event & manual) || !open())) continue;
        player.play(static_cast<Cue>(event & ~manual));
        drain = buffers + 1;
      }
      if (!drain) continue;
      const bool playing = player.active();
      auto error = transmit(player);
      if (error == ESP_OK && !playing && --drain == 0) {
        error = stop();
        if (error == ESP_OK) retry = true;
      }
      if (error != ESP_OK) {
        fault(error);
        player = {};
        drain = 0;
        if (retry) {
          retry = false;
          open();
        } else {
          const auto cleanup = close();
          if (cleanup != ESP_OK) fault(cleanup);
        }
      }
    }
  }
};

} // namespace board
