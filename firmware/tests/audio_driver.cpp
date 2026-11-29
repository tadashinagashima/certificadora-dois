#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
#include <vector>

#include "ArcadeSound.h"
using namespace board;
#define CHECK(x)                            \
  do {                                      \
    if (!(x)) throw std::runtime_error(#x); \
  } while (false)
struct End {};
enum Test {
  Normal,
  Partial,
  Persistent,
  Timeout,
  Init,
  Allocate,
  Enable,
  Disable,
  Task,
  MidCue,
  Rearm
};
static Test test;
static ArcadeSound* player;
static void (*worker)(void*);
static bool pending, connected, on, allocated, didReplace;
static unsigned notification, waits, writes, opens, failWrites, createCalls,
    closes, blocks;
static std::vector<uint32_t> audio;
void gpio_reset_pin(int p) { CHECK(p == 25); }
void gpio_set_direction(int p, int d) { CHECK(p == 25 && d == 1); }
void gpio_set_level(int p, int v) { CHECK(p == 25 && v == 0); }
void esp_rom_gpio_connect_out_signal(int p, int sig, bool a, bool b) {
  CHECK(p == 25 && !a && !b);
  connected = sig == 42;
}
int i2s_new_channel(i2s_chan_config_t* c, void** h, void**) {
  CHECK(!allocated && c->dma_desc_num == 3 && c->dma_frame_num == 192 &&
        c->auto_clear_after_cb);
  if (++opens <= 2 && test == Allocate) return ESP_ERR_NO_MEM;
  *h = (void*)1;
  allocated = true;
  return 0;
}
int i2s_channel_init_std_mode(void*, i2s_std_config_t* c) {
  CHECK(c->clk_cfg.rate == 96000 && c->slot_cfg.bits == 32 &&
        c->slot_cfg.mode == 2);
  CHECK(c->gpio_cfg.mclk == -1 && c->gpio_cfg.bclk == -1 &&
        c->gpio_cfg.ws == -1 && c->gpio_cfg.dout == -1 &&
        c->gpio_cfg.din == -1);
  return test == Init && opens <= 2 ? ESP_ERR_NO_MEM : 0;
}
int i2s_channel_enable(void*) {
  CHECK(!on);
  if (test == Enable && opens == 1) return ESP_ERR_INVALID_STATE;
  on = true;
  return 0;
}
int i2s_channel_disable(void*) {
  CHECK(!connected && on);
  if (test == Disable && closes == 0) {
    ++closes;
    return ESP_ERR_TIMEOUT;
  }
  on = false;
  return 0;
}
int i2s_del_channel(void*) {
  CHECK(!connected && !on && allocated);
  allocated = false;
  return 0;
}
int xTaskCreatePinnedToCore(void (*fn)(void*), const char*, unsigned stack,
                            void* ctx, int priority, void** handle, int core) {
  ++createCalls;
  CHECK(stack >= 3072 && core == 0 && priority == 2);
  if (test == Task && createCalls == 1) return 0;
  worker = fn;
  player = (ArcadeSound*)ctx;
  *handle = ctx;
  return 1;
}
int64_t esp_timer_get_time() {
  static int64_t t = 0;
  return ++t;
}
int xTaskNotify(void*, uint32_t v, int) {
  pending = true;
  notification = v;
  return 1;
}
int xTaskNotifyWait(unsigned, unsigned, uint32_t* v, unsigned wait) {
  if (wait == portMAX_DELAY && !pending) {
    CHECK(!on && !connected);
    if (waits++ == 0 || (!blocks && waits < 5) ||
        (test == MidCue && waits <= 2) || (test == Rearm && waits <= 4)) {
      if (player->ready()) {
        player->play(Cue::Move);
        player->play(Cue::Capture);
      } else {
        unsigned saved = notification;
        player->play(Cue::Mate);
        CHECK(!pending && notification == saved);
        CHECK(player->audition());
      }
    } else
      throw End{};
  }
  if (wait == 0 && test == Normal && blocks == 3 && !didReplace) {
    player->play(Cue::Mate);
    didReplace = true;
  }
  if (!pending) return 0;
  *v = notification;
  pending = false;
  return 1;
}
int i2s_channel_write(void*, const void* src, size_t n, size_t* actual,
                      unsigned timeout) {
  CHECK(on && connected && n == 1536 && timeout == 25);
  ++writes;
  if ((test == MidCue && writes == 9) ||
      (test == Rearm && (waits == 1 || waits == 3) && blocks % 3 == 2)) {
    *actual = n / 3;
    return ESP_ERR_TIMEOUT;
  }
  if (failWrites) {
    --failWrites;
    *actual = n / 2;
    return test == Timeout ? ESP_ERR_TIMEOUT : ESP_OK;
  }
  ++blocks;
  auto p = (const uint32_t*)src;
  audio.insert(audio.end(), p, p + n / 4);
  *actual = n;
  return 0;
}
static void pack() {
  for (unsigned i = 0; i <= 255; ++i) {
    uint32_t w[8];
    pwm::encode(static_cast<uint8_t>(i), w);
    unsigned sum = 0;
    for (unsigned lane = 0; lane < 4; ++lane) {
      unsigned bits = 0;
      bool low = false;
      for (unsigned j = 0; j < 64; ++j) {
        bool high = w[lane * 2 + j / 32] & (1u << (31 - j % 32));
        CHECK(!high || !low);
        low |= !high;
        bits += high;
      }
      CHECK(bits == i / 4 || bits == i / 4 + 1);
      sum += bits;
    }
    CHECK(sum == i);
  }
}
int main() {
  pack();
  for (auto scenario : {Normal, Partial, Persistent, Timeout, Init, Allocate,
                        Enable, Disable, Task, MidCue, Rearm}) {
    test = scenario;
    ArcadeSound sound;
    worker = nullptr;
    pending = connected = on = allocated = didReplace = false;
    waits = writes = opens = createCalls = closes = blocks = 0;
    audio.clear();
    failWrites = (test == Persistent)                   ? 2
                 : (test == Partial || test == Timeout) ? 1
                                                        : 0;
    sound.begin();
    if (test == Task) {
      CHECK(!sound.ready() && sound.faults() == 1);
      CHECK(sound.audition());
    }
    try {
      worker(&sound);
    } catch (End&) {
    }
    unsigned failures = (test == Init || test == Allocate ||
                         test == Persistent || test == Rearm)
                            ? 2
                        : test == Normal ? 0
                                         : 1;
    CHECK(sound.faults() == failures && sound.ready() &&
          sound.maxRenderUs() == 1);
    CHECK(opens <= 3 && allocated && !on && !connected && blocks > 0 &&
          blocks < 600);
    CHECK((sound.lastError() != 0) == (failures != 0));
    if (test == Normal) {
      CHECK(didReplace);
      SamplePlayer synth;
      synth.play(Cue::Capture);
      std::vector<uint32_t> ref;
      for (unsigned k = 0; k < blocks; ++k) {
        if (k == 3) synth.play(Cue::Mate);
        uint8_t d[48];
        synth.render(d, 48);
        for (auto duty : d) {
          uint32_t w[8];
          pwm::encode(duty, w);
          ref.insert(ref.end(), w, w + 8);
        }
      }
      CHECK(audio == ref && !synth.active());
    }
    if (test != Disable)
      CHECK(std::all_of(audio.end() - 4 * 384, audio.end(),
                        [](uint32_t x) { return !x; }));
    if (test == Persistent || test == Rearm) CHECK(sound.recoveries() == 2);
  }
  std::cout << "256 duty values; replacement, drain/LOW, timeout, partial "
               "write, repeated failure, manual recovery, channel "
               "init/allocation/enable/disable and task allocation passed\n";
}