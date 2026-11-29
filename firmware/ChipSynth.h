#pragma once

#include <cstddef>
#include <cstdint>

namespace board {

enum class Cue { Move, Capture, Castle, EnPassant, Promote, Check, Mate, Lesson, Finish, Correct, Prompt, None };

// Instrument scores use milliseconds, Hz and peak amplitude in DAC codes.
namespace chip {
constexpr unsigned sampleRate = 24000;
enum Instrument { Glass, Bass, Reed, Drum, Air, Pulse };
struct Note {
  unsigned short at, duration, from, to;
  Instrument instrument;
  unsigned char gain;
};
struct Score { const Note* notes; unsigned count; };
template<unsigned N> constexpr Score score(const Note (&notes)[N]) { return {notes, N}; }

inline Score phrase(Cue cue) {
  static constexpr Note move[] = {{0,57,690,860,Glass,31},{22,64,1175,1175,Reed,19}};
  static constexpr Note capture[] = {
    {0,66,1750,390,Air,46},{0,143,350,99,Drum,61},{12,100,659,165,Reed,33},
    {88,95,196,196,Bass,43},{112,110,494,330,Glass,34}};
  static constexpr Note castle[] = {
    {0,111,196,220,Bass,45},{0,65,580,480,Drum,34},{64,116,330,330,Pulse,32},
    {118,83,650,520,Drum,33},{132,171,440,440,Glass,42},{156,133,294,294,Bass,36}};
  static constexpr Note pass[] = {
    {0,113,660,1670,Air,37},{5,90,494,784,Glass,37},{100,69,1320,370,Air,34},
    {142,108,260,135,Drum,44},{166,113,659,659,Reed,33}};
  static constexpr Note promote[] = {
    {0,134,294,588,Bass,33},{0,132,370,740,Glass,29},{35,145,440,880,Glass,31},
    {74,159,554,1109,Glass,33},{116,164,740,1480,Glass,32},{152,126,880,1760,Air,18},
    {183,113,1175,1175,Reed,32},{197,98,1480,1480,Glass,32}};
  static constexpr Note check[] = {
    {0,202,233,246,Bass,42},{0,185,466,493,Reed,40},{15,180,494,523,Glass,31},
    {237,156,311,294,Bass,45},{237,157,622,588,Reed,36},{252,138,880,831,Glass,29}};
  static constexpr Note mate[] = {
    {0,174,290,110,Drum,54},{0,228,147,147,Bass,45},{12,189,440,440,Reed,33},
    {114,123,523,523,Glass,37},{205,160,659,659,Reed,39},{213,160,196,196,Bass,36},
    {317,105,720,190,Air,31},{363,210,294,294,Bass,43},{364,224,587,587,Reed,33},
    {410,224,740,740,Glass,38},{472,342,880,880,Glass,36},
    {605,345,294,294,Bass,39},{625,348,1175,1175,Glass,39},{647,331,740,740,Reed,25}};
  static constexpr Note lesson[] = {
    {0,101,587,587,Glass,39},{48,119,740,740,Glass,38},{104,184,880,880,Reed,36},
    {109,185,294,294,Bass,35},{171,167,1175,1175,Glass,35}};
  static constexpr Note finish[] = {{0,210,440,440,Reed,32},{31,200,659,659,Glass,31},
    {153,262,294,294,Bass,39},{171,238,587,587,Glass,33}};
  static constexpr Note correct[] = {{0,118,372,273,Reed,44},{7,95,390,185,Air,23},
    {150,169,262,196,Bass,43},{150,124,330,233,Reed,31}};
  static constexpr Note prompt[] = {{0,103,587,587,Glass,39},{111,149,784,784,Glass,37},
    {119,118,392,392,Pulse,24}};
  switch (cue) {
    case Cue::Move: return score(move);
    case Cue::Capture: return score(capture);
    case Cue::Castle: return score(castle);
    case Cue::EnPassant: return score(pass);
    case Cue::Promote: return score(promote);
    case Cue::Check: return score(check);
    case Cue::Mate: return score(mate);
    case Cue::Lesson: return score(lesson);
    case Cue::Finish: return score(finish);
    case Cue::Correct: return score(correct);
    case Cue::Prompt: return score(prompt);
    case Cue::None: return {};
  }
  return {};
}

// DDS with 24-bit phase. The table represents one full period.
inline int sine(uint32_t phase) {
  static constexpr int8_t table[] = {
    0, 3, 6, 9, 12, 16, 19, 22, 25, 28, 31, 34, 37, 40, 43, 46,
    49, 51, 54, 57, 60, 63, 65, 68, 71, 73, 76, 78, 81, 83, 85, 88,
    90, 92, 94, 96, 98, 100, 102, 104, 106, 107, 109, 111, 112, 113, 115, 116,
    117, 118, 120, 121, 122, 122, 123, 124, 125, 125, 126, 126, 126, 127, 127, 127,
    127, 127, 127, 127, 126, 126, 126, 125, 125, 124, 123, 122, 122, 121, 120, 118,
    117, 116, 115, 113, 112, 111, 109, 107, 106, 104, 102, 100, 98, 96, 94, 92,
    90, 88, 85, 83, 81, 78, 76, 73, 71, 68, 65, 63, 60, 57, 54, 51,
    49, 46, 43, 40, 37, 34, 31, 28, 25, 22, 19, 16, 12, 9, 6, 3,
    0, -3, -6, -9, -12, -16, -19, -22, -25, -28, -31, -34, -37, -40, -43, -46,
    -49, -51, -54, -57, -60, -63, -65, -68, -71, -73, -76, -78, -81, -83, -85, -88,
    -90, -92, -94, -96, -98, -100, -102, -104, -106, -107, -109, -111, -112, -113, -115, -116,
    -117, -118, -120, -121, -122, -122, -123, -124, -125, -125, -126, -126, -126, -127, -127, -127,
    -127, -127, -127, -127, -126, -126, -126, -125, -125, -124, -123, -122, -122, -121, -120, -118,
    -117, -116, -115, -113, -112, -111, -109, -107, -106, -104, -102, -100, -98, -96, -94, -92,
    -90, -88, -85, -83, -81, -78, -76, -73, -71, -68, -65, -63, -60, -57, -54, -51,
    -49, -46, -43, -40, -37, -34, -31, -28, -25, -22, -19, -16, -12, -9, -6, -3,
  };
  return table[(phase >> 16) & 255];
}

class Synth {
 public:
  void play(Cue cue) {
    score_ = phrase(cue);
    at_ = next_ = count_ = 0;
    tail_ = last_; fade_ = 24;
    noise_ = 0x5a17d4b3;
  }
  bool active() const { return next_ < score_.count || count_ != 0; }

  void render(uint8_t* out, size_t size) {
    for (size_t i = 0; i < size; ++i, ++at_) {
      while (next_ < score_.count && at_ == score_.notes[next_].at * samplesPerMs)
        start(score_.notes[next_++]);
      int mix = 0;
      for (unsigned n = 0; n < count_;) {
        mix += sample(voices_[n]);
        if (!voices_[n].left) voices_[n] = voices_[--count_];
        else ++n;
      }
      if (fade_) mix += tail_ * int(fade_--) / 24;
      last_ = mix < -127 ? -127 : mix > 127 ? 127 : mix;
      out[i] = uint8_t(128 + last_);
    }
  }

 private:
  static constexpr unsigned samplesPerMs = sampleRate / 1000;
  struct Voice {
    uint32_t phase, step, age;
    int32_t glide;
    unsigned left, decay;
    Instrument instrument;
    int gain, filtered;
  };
  Voice voices_[6]{};
  Score score_{};
  unsigned count_ = 0, at_ = 0, next_ = 0, fade_ = 0;
  uint32_t noise_ = 1;
  int last_ = 0, tail_ = 0;

  static int32_t tuning(unsigned hz) { return int32_t((uint64_t(hz) << 24) / sampleRate); }
  void start(const Note& note) {
    if (count_ == sizeof(voices_) / sizeof(voices_[0])) return;
    const unsigned duration = note.duration * samplesPerMs;
    auto step = tuning(note.from);
    voices_[count_++] = {0, uint32_t(step), 0, (tuning(note.to) - step) / int(duration),
                         duration, (1u << 22) / duration, note.instrument, note.gain, 0};
  }
  int sample(Voice& v) {
    // A two-millisecond attack and a decaying envelope prevent hard edges.
    const int release = int((v.left * v.decay) >> 14);
    int envelope = v.age < 48 ? int(v.age) * release / 48 : release;
    const auto p = v.phase;
    int wave = sine(p);
    switch (v.instrument) {
      case Glass: { // Decaying FM sidebands over a stable fundamental.
        const int mod = sine(p * 3) * release;
        wave = sine(p + uint32_t(mod * 98));
        envelope = envelope * release / 256;
        break;
      }
      case Bass:
        wave = (3 * wave + sine(p * 2) + sine(p * 3) / 2) / 4;
        break;
      case Reed: // Odd harmonics give the sustained voice a hollow edge.
        wave = (4 * wave + 2 * sine(p * 3) + sine(p * 5)) / 6;
        break;
      case Pulse: // A narrow-duty pulse with the top partials rolled off.
        wave = (4 * wave + 3 * sine(2 * p) + sine(3 * p) - sine(5 * p)) / 7;
        break;
      case Drum:
        wave = sine(p + uint32_t(sine(p * 2) * release * 104));
        envelope = envelope * release / 256;
        break;
      case Air: {
        noise_ ^= noise_ << 13; noise_ ^= noise_ >> 17; noise_ ^= noise_ << 5;
        const int white = int(noise_ >> 24) - 128;
        v.filtered += (white - v.filtered) / 4;
        wave = (white - v.filtered + sine(p) / 2) * 3 / 4;
        break;
      }
    }
    ++v.age; --v.left;
    v.phase += v.step; v.step += v.glide;
    return wave * envelope * v.gain / 32768;
  }
};
} // namespace chip
} // namespace board
