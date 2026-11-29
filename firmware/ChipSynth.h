#pragma once

#include <cstddef>
#include <cstdint>

namespace board {

enum class Cue { Move, Capture, Castle, EnPassant, Promote, Check, Mate, Lesson, Finish, Correct, Prompt, None };

// Score entries are onset and duration in milliseconds, pitch in Hz, and level.
namespace chip {
constexpr unsigned sampleRate = 24000;
enum Instrument { Mallet, Flute, String, Bass };
struct Note { unsigned short at, duration, hz; Instrument instrument; unsigned char gain; };
struct Score { const Note* notes; unsigned count; };
template<unsigned N> constexpr Score score(const Note (&notes)[N]) { return {notes, N}; }

inline Score phrase(Cue cue) {
  static constexpr Note move[] = {{0,84,523,Mallet,51},{26,72,784,Flute,23}};
  static constexpr Note capture[] = {
    {0,112,196,Bass,55},{0,96,392,Mallet,56},{54,115,494,String,43},{96,150,659,Mallet,55}};
  static constexpr Note castle[] = {
    {0,136,220,Bass,49},{0,102,440,String,42},{76,122,330,Mallet,48},
    {148,156,494,String,48},{154,158,247,Bass,39}};
  static constexpr Note pass[] = {
    {0,98,587,Flute,49},{53,112,784,Flute,42},{137,90,330,Mallet,44},{164,120,494,String,39}};
  static constexpr Note promote[] = {
    {0,136,330,String,43},{0,107,494,Mallet,51},{48,126,622,Flute,42},
    {91,137,740,Mallet,48},{143,140,988,Flute,44},{180,115,740,String,31}};
  static constexpr Note check[] = {
    {0,147,330,Bass,44},{0,145,659,Flute,46},{146,182,587,String,51},{156,166,392,Mallet,39}};
  static constexpr Note mate[] = {
    {0,190,196,Bass,44},{0,142,392,String,49},{94,142,494,Mallet,51},
    {192,143,587,Flute,53},{266,142,392,Bass,38},{318,221,784,String,56},
    {450,209,659,Flute,44},{545,324,262,Bass,42},{553,365,523,String,49},
    {591,320,659,Mallet,40},{650,307,784,Flute,44}};
  static constexpr Note lesson[] = {
    {0,121,523,Mallet,49},{80,122,659,Flute,46},{157,154,784,Mallet,51},
    {234,200,440,Bass,34},{247,222,880,Flute,49},{291,171,659,String,31}};
  static constexpr Note finish[] = {{0,171,494,Flute,40},{104,214,392,String,40},{151,231,196,Bass,36}};
  static constexpr Note correct[] = {{0,112,440,String,44},{115,162,349,Mallet,47}};
  static constexpr Note prompt[] = {{0,121,523,Mallet,38},{107,155,659,Flute,43}};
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
    tail_ = last_;
    fade_ = tail_ ? 48 : 0;
  }

  bool active() const { return next_ < score_.count || count_ || fade_; }

  // Unsigned duty. Each voice brings its own bias in and out with its envelope.
  // Silence therefore requires no carrier and no DC through the headset.
  void render(uint8_t* out, size_t size) {
    for (size_t i = 0; i < size; ++i, ++at_) {
      while (next_ < score_.count && score_.notes[next_].at * samplesPerMs == at_)
        start(score_.notes[next_++]);
      unsigned mix = fade_ ? tail_ * fade_-- / 48 : 0;
      for (unsigned n = 0; n < count_;) {
        mix += sample(voices_[n]);
        if (!voices_[n].left) voices_[n] = voices_[--count_];
        else ++n;
      }
      last_ = mix > 255 ? 255 : mix;
      out[i] = static_cast<uint8_t>(last_);
    }
  }

 private:
  static constexpr unsigned samplesPerMs = sampleRate / 1000;
  struct Voice {
    const Note* note;
    uint32_t phase, step;
    unsigned left, decay, attack;
  };
  Voice voices_[6]{};
  Score score_{};
  unsigned count_ = 0, at_ = 0, next_ = 0, fade_ = 0, last_ = 0, tail_ = 0;

  void start(const Note& note) {
    const unsigned duration = note.duration * samplesPerMs;
    if (count_ == sizeof(voices_) / sizeof(voices_[0])) return;
    const auto step = static_cast<uint32_t>((uint64_t(note.hz) << 24) / sampleRate);
    voices_[count_++] = {&note, 0, step, duration, (1u << 22) / duration, 0};
  }

  static unsigned sample(Voice& v) {
    const auto& note = *v.note;
    const auto p = v.phase;
    const int fundamental = sine(p);
    int wave = fundamental;
    unsigned release = (v.left * v.decay) >> 14;
    // Q12 attack steps yield about 5 ms for a mallet and 14 ms for a flute.
    unsigned rise = 20;
    switch (note.instrument) {
      case Mallet:
        wave = (8 * fundamental + 2 * sine(p * 2) + sine(p * 3)) / 11;
        release = release * release / 256;
        rise = 34;
        break;
      case Flute:
        wave = (12 * fundamental + sine(p * 2)) / 13;
        release = release * (512 - release) / 256;
        rise = 12;
        break;
      case String:
        wave = (7 * fundamental + 2 * sine(p * 2) + sine(p * 3)) / 10;
        break;
      case Bass:
        wave = (5 * fundamental + 2 * sine(p * 2)) / 7;
        break;
    }
    unsigned envelope = release * v.attack / 4096;
    v.attack = v.attack + rise < 4096 ? v.attack + rise : 4096;
    v.phase += v.step;
    --v.left;
    return unsigned(128 + wave) * envelope * note.gain / 32768;
  }
};
} // namespace chip
} // namespace board
