#pragma once

#include <atomic>
#include <driver/dac_continuous.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "board_config.h"
#include "ChipSynth.h"

namespace board {

// Only the worker on core 0 renders audio and waits for DMA. The board loop
// submits one replaceable notification and never waits for a sample buffer.
class ArcadeSound {
 public:
  void begin() {
    static_assert(SPEAKER_PIN == 25, "ESP32 DAC channel 0 uses GPIO25");
    static_assert(CONFIG_DAC_DMA_AUTO_16BIT_ALIGN, "Driver expands unsigned PCM to I2S slots");
    dac_continuous_config_t config{};
    config.chan_mask = DAC_CHANNEL_MASK_CH0;
    config.desc_num = 6;
    config.buf_size = blockSamples * 2;
    config.freq_hz = chip::sampleRate;
    config.clk_src = DAC_DIGI_CLK_SRC_DEFAULT;
    config.chan_mode = DAC_CHANNEL_MODE_SIMUL;
    if (dac_continuous_new_channels(&config, &dac_) != ESP_OK) return;
    if (dac_continuous_enable(dac_) == ESP_OK) {
      if (xTaskCreatePinnedToCore(run, "audio", 3072, this, 2, &worker_, 0) == pdPASS) return;
      dac_continuous_disable(dac_);
    }
    dac_continuous_del_channels(dac_);
    dac_ = nullptr;
  }

  void play(Cue cue) {
    if (cue != Cue::None && ready())
      xTaskNotify(worker_, static_cast<uint32_t>(cue), eSetValueWithOverwrite);
  }
  bool ready() const { return worker_ && !writeError_.load(); }
  unsigned maxRenderUs() const { return maxRenderUs_.load(); }

  const char* audition() {
    static constexpr struct { Cue cue; const char* name; } list[] = {
      {Cue::Move,"lance"}, {Cue::Capture,"captura"}, {Cue::Castle,"roque"}, {Cue::EnPassant,"en passant"},
      {Cue::Promote,"promocao"}, {Cue::Check,"xeque"}, {Cue::Mate,"xeque-mate"},
      {Cue::Lesson,"licao concluida"}, {Cue::Finish,"fim de partida"}, {Cue::Prompt,"conferencia"},
      {Cue::Correct,"correcao"}
    };
    const auto& choice = list[next_];
    next_ = (next_ + 1) % (sizeof(list) / sizeof(list[0]));
    play(choice.cue);
    return choice.name;
  }

 private:
  static constexpr unsigned blockSamples = 96;
  dac_continuous_handle_t dac_ = nullptr;
  TaskHandle_t worker_ = nullptr;
  std::atomic<bool> writeError_{false};
  std::atomic<unsigned> maxRenderUs_{0};
  unsigned next_ = 0;
  static void run(void* context) { static_cast<ArcadeSound*>(context)->stream(); }

  void stream() {
    chip::Synth synth;
    uint8_t block[blockSamples];
    // Charge the AC coupling capacitor gradually before the first effect.
    for (unsigned level = 0; level < 128; level += 16) {
      for (unsigned i = 0; i < blockSamples; ++i) block[i] = level + i * 16 / blockSamples;
      if (!write(block)) return;
    }
    bool prime = true;
    for (;;) {
      uint32_t cue;
      const auto wait = prime || synth.active() ? 0 : portMAX_DELAY;
      if (xTaskNotifyWait(0, UINT32_MAX, &cue, wait) == pdTRUE)
        synth.play(static_cast<Cue>(cue));
      prime = false;
      const auto start = esp_timer_get_time();
      synth.render(block, blockSamples);
      const auto elapsed = static_cast<unsigned>(esp_timer_get_time() - start);
      if (elapsed > maxRenderUs_.load()) maxRenderUs_.store(elapsed);
      if (!write(block)) return;
    }
  }

  bool write(uint8_t (&block)[blockSamples]) {
    size_t loaded = 0;
    if (dac_continuous_write(dac_, block, sizeof(block), &loaded, 100) == ESP_OK && loaded == sizeof(block))
      return true;
    writeError_.store(true);
    vTaskSuspend(nullptr);
    return false;
  }
};

} // namespace board
