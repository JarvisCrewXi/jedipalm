#pragma once
#include <algorithm>
#include <cmath>
#include <array>
#include <vector>
namespace spectre {
// A low-latency pitch shifter for a pitch pedal: the delay-line method of rack
// and early pedal units, with the splices placed so they cannot be heard.
//
// A read head plays the recent input back faster (up) or slower (down). When it
// runs out of room it jumps, and the old and new heads crossfade:
//  - Where to jump is found by correlation: the jump whose recent waveform best
//    matches the old head's, refined to a fraction of a sample. Going up it is
//    about one cycle of the note (pitch-synchronous), so a note change smears
//    for a cycle instead of replaying the last 20 ms of the old note, and the
//    splices repeat in step with the note instead of buzzing against it.
//  - The match is judged on the last 16 ms, longer than a low power chord's
//    common period (8 ms let a one-root-cycle jump through on drop D, which
//    flipped the fifth's phase at every splice).
//  - The crossfade's gain follows how well the heads match, so the level stays
//    flat through every splice (an equal-power fade bumps 3 dB on a match).
//  - Going up, the heads read a copy of the input low-passed below Nyquist / r,
//    so the top of a DI does not fold back as hash. Reads are 4-point Hermite.
//  - Going down on a chord, a poor match waits and lets the head fall further
//    back, up to 60 ms, until it reaches the chord's common period. It looks
//    again every 64 samples (at 48 kHz), and never past the moment it must
//    splice: every 16 searched four times as often for the same splices,
//    and those searches were the most of its cost.
//  - A new pick (attack(), from AUTO's ears) going down jumps the head to the
//    pick itself under a short fade the attack hides: otherwise the head is
//    still 10 to 60 ms back in the old note, and the new one arrives late and
//    smeared by a splice between two notes.
// At 0 semitones it fades to the input over 10 ms: no delay and no change.
// The shift itself glides (setGlide), so a pedal's MIDI steps never zipper.
//  - Stereo: the side, (L - R) / 2, rides on a second line read by the same
//    heads through the same splices, so both sides shift together and none of
//    the original pitch is left in the stereo spread (until 3.5.0 only the mono
//    sum shifted, and a chorus, delay or reverb in front leaked through dry).
//
// Developed from a Python prototype with measured splice artifacts.
class Shifter {
public:
 void prepare(double sampleRate) {
  rate = sampleRate;
  const auto ms = [&](double m) { return float(sampleRate * m / 1000.); };
  W = ms(26); Wmax = ms(60); Fmax = int(ms(10)); L = std::max(16, int(ms(16))); lead = int(ms(4));
  size = 1; while (size < int(Wmax) + L + 64) size <<= 1;
  mask = size - 1;
  buffer.assign(size_t(size), 0.f); sideBuffer.assign(size_t(size), 0.f); scratch.assign(size_t(size), 0.f); ref.assign(size_t(L), 0.f); coarse.assign(size_t(size / 2 + 1), 0.f); ref4.assign(size_t(L + 2), 0.f);
  // The search's grid is in samples at 48 kHz: at 88.2 kHz and up it
  // keeps its 48 kHz spacing (every hop-th sample), so a search costs the
  // same at any rate instead of growing with its square.
  hop = std::max(1, int(std::lround(sampleRate / 48000.)));
  const int stride = 4 * hop;
  phase.assign(size_t(stride), std::vector<float>(size_t(size / stride + 2), 0.f));
  phaseEnergy.assign(size_t(stride), std::vector<double>(size_t(size / stride + 3), 0.));
  kw = float(1. - std::exp(-1. / (0.010 * sampleRate)));
  setGlide(90);
  reset();
 }
 void reset() {
  std::fill(buffer.begin(), buffer.end(), 0.f); std::fill(sideBuffer.begin(), sideBuffer.end(), 0.f);
  write = 0; n = 0; retry = 0; d = W * .5f; fading = false; Jlast = .4f * W;
  glided = 0; wet = 0; z1 = z2 = s1 = s2 = 0; cold = sideCold = true; coeffRatio = 0; loud = 0; splices = poor = attacks = 0;
 }
 // A pick was heard: going down, start the head on it (see above).
 void attack() noexcept {
  sincePick = 0;
  if (wet == 0.f || fading || glided > -.05f) return;
  const float to = std::max(D0 + 1, float(rate * .0025));
  if (d > to + float(rate * .003)) { begin(to, std::max(16, int(rate * .004)), 1.f); --splices; ++attacks; }
 }
 // For measurement: splices so far, and those that matched poorly while the input was loud.
 long long splices = 0, poor = 0, attacks = 0, poorNearPick = 0, sincePick = 1 << 30;
 // How long a change of shift takes to arrive (95% of the way; the last hundredth
 // of a semitone snaps, so a glide lands instead of creeping).
 void setGlide(float milliseconds) {
  kg = float(1. - std::exp(-3. / (std::max(.5, double(milliseconds)) * .001 * rate)));
 }
 // Jump straight to a shift (a preset or a fresh engage), without the glide.
 void snapTo(float semitones) { glided = semitones; }
 // Keeps the line filled while the pedal is off, so engaging never plays stale audio.
 void push(float x, float side = 0) noexcept { ++write; buffer[size_t(write & mask)] = x; sideBuffer[size_t(write & mask)] = side; cold = sideCold = true; wet = 0; fading = false; ++n; }

 float process(float x, float semitones) noexcept { return run<false>(x, semitones, 0, nullptr); }
 // Stereo: x is the mono sum, side (L - R) / 2; the shifted side comes back in sideOut.
 float process(float x, float semitones, float side, float& sideOut) noexcept { return run<true>(x, semitones, side, &sideOut); }
 float delayMilliseconds() const noexcept { return float(d / rate * 1000.); }
 float wetness() const noexcept { return wet; }
 float currentShift() const noexcept { return glided; }

private:
 template <bool Side> float run(float x, float semitones, float side, float* sideOut) noexcept {
  glided += (semitones - glided) * kg;
  if (std::abs(semitones - glided) < .01f) glided = semitones;
  const float r = std::exp2(glided / 12.f), speed = 1.f - r;   // change of delay per sample
  ++write;
  buffer[size_t(write & mask)] = r > 1.f ? antialias(x, r) : (cold = true, x);
  if constexpr (Side) sideBuffer[size_t(write & mask)] = r > 1.f ? lowpass(side, s1, s2, sideCold) : (sideCold = true, side);
  loud = std::max(std::abs(x), loud * .9997f); ++sincePick;
  if (!fading && std::abs(speed) > 1e-6f && n >= retry) splice(speed);
  float y, ys = 0;
  if (fading) {
   const float t = 1.f - float(fade) / float(fadeLength);
   const float in = .5f - .5f * std::cos(3.14159265f * t), out = 1.f - in;
   const float norm = std::max(std::sqrt(out * out + in * in + 2.f * match * out * in), 1e-6f);   // flat level however well they match
   y = (out * read(buffer, old) + in * read(buffer, d)) / norm;
   if constexpr (Side) ys = (out * read(sideBuffer, old) + in * read(sideBuffer, d)) / norm;
   old = std::clamp(old + speed, D0, Wmax);
   if (--fade <= 0) fading = false;
  } else { y = read(buffer, d); if constexpr (Side) ys = read(sideBuffer, d); }
  d = std::clamp(d + speed, D0, Wmax);
  // At the heel the pedal is dry with no delay at all.
  // A glide back to the heel is heard all the way down before the dry note takes over.
  const float target = std::abs(semitones) > .02f || std::abs(glided) > .02f ? 1.f : 0.f;
  wet += (target - wet) * kw;
  if (target == 0.f && wet < 1e-4f) wet = 0; else if (target == 1.f && wet > .9999f) wet = 1;
  ++n;
  if constexpr (Side) *sideOut = wet == 0.f ? side : wet == 1.f ? ys : side + (ys - side) * wet;
  return wet == 0.f ? x : wet == 1.f ? y : x + (y - x) * wet;
 }
 double rate = 48000;
 float W = 1248, Wmax = 2880, D0 = 3;   // usual and longest head delay; closest a head may read (Hermite looks two ahead)
 int Fmax = 480, L = 384, lead = 192;
 int size = 4096, mask = 4095;
 std::vector<float> buffer, sideBuffer, scratch, ref;
 long long write = 0, n = 0, retry = 0;
 float loud = 0, d = 624, old = 0, match = 0, Jlast = 500, glided = 0, wet = 0, kg = .001f, kw = .002f;
 int fade = 0, fadeLength = 1; bool fading = false;
 bool cold = true, sideCold = true;
 float s1 = 0, s2 = 0;   // the side's anti-alias filter
 float z1 = 0, z2 = 0, b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, coeffRatio = 0;
 static constexpr float accept = .95f, tolerance = .03f;

 float at(long long i) const noexcept { return buffer[size_t(i & mask)]; }
 float read(const std::vector<float>& line, float delay) const noexcept {
  const double pos = double(write) - double(delay);
  const auto i1 = (long long)std::floor(pos); const float f = float(pos - double(i1));
  const auto from = [&](long long i) { return line[size_t(i & mask)]; };
  const float y0 = from(i1 - 1), y1 = from(i1), y2 = from(i1 + 1), y3 = from(i1 + 2);
  const float c1 = .5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.f * y2 - .5f * y3, c3 = .5f * (y3 - y0) + 1.5f * (y1 - y2);
  return ((c3 * f + c2) * f + c1) * f + y1;
 }
 float antialias(float x, float r) noexcept {
  if (std::abs(r - coeffRatio) > .01f) {
   coeffRatio = r;
   const double fc = std::min(.45 * rate / r, .45 * rate), w = 2 * 3.141592653589793 * fc / rate, alpha = std::sin(w) / (2 * .7071), c = std::cos(w), a0 = 1 + alpha;
   b0 = float((1 - c) / 2 / a0); b1 = float((1 - c) / a0); b2 = b0; a1 = float(-2 * c / a0); a2 = float((1 - alpha) / a0);
  }
  // Starting cold, it starts as if the input had always been there: from
  // zero its first output was a step written into the line (a click heard
  // the head's delay later, on engaging at a rising interval).
  return lowpass(x, z1, z2, cold);
 }
 float lowpass(float x, float& w1, float& w2, bool& start) const noexcept {
  if (start) { w1 = w2 = x / (1 + a1 + a2); start = false; }
  const float v = x - a1 * w1 - a2 * w2, y = b0 * v + b1 * w1 + b2 * w2;   // direct form II
  w2 = w1; w1 = v; return y;
 }
 void splice(float speed) noexcept {
  const int F = int(std::min(float(Fmax), .45f * W / std::abs(speed)));
  if (speed < 0) {   // shifting up: the head is catching up with the input
   const int Fw = int(std::min(float(Fmax), .5f * Jlast / -speed));
   if (d + speed * float(Fw + lead) > D0) return;
   const bool forced = d + speed * float(Fw + 16) <= D0;
   const int Fs = std::max(16, int(std::min(float(Fw), (d - D0) / -speed)));
   float c; const float nd = bestJump(d - speed * float(Fs) + 16, Wmax, c);
   // Look again a little later, but never past the moment the splice is forced.
   if (c >= accept || forced) { Jlast = nd - d; begin(nd, Fs, c); } else retry = n + std::clamp((long long)((d - D0) / -speed) - (Fw + 16), 1LL, 64LL * hop);
  } else {           // shifting down: the head is falling behind
   if (d + speed * float(F + lead) < W) return;
   float c; const float nd = bestJump(D0, d - speed * float(F) - .15f * W, c);
   if (c >= accept || d + speed * float(F + 16) >= Wmax) begin(nd, F, c); else retry = n + std::clamp((long long)((Wmax - d) / speed) - (F + 16), 1LL, 64LL * hop);
  }
 }
 void begin(float to, int length, float c) noexcept {
  old = d; d = to; fade = fadeLength = std::max(1, length); match = c; fading = true;
  ++splices; if (c < .85f && loud > .05f) { ++poor; if (sincePick < rate * .04) ++poorNearPick; }
 }

 // The delay in [lo, hi] whose last L samples best match the head at delay dd:
 // the shortest that matches nearly as well as the best (latency stays low),
 // refined to a fraction of a sample. A coarse pass at half resolution finds
 // it; the full-resolution pass climbs to its peak.
 float bestJump(float lo, float hi, float& corr) noexcept {
  const float headDelay = d;
  lo = std::max(lo, D0); hi = std::min(hi, Wmax);
  if (hi - lo < 2) { corr = 0; return hi; }
  const double headPos = double(write) - double(headDelay);
  const auto p = (long long)std::llround(headPos); const float frac = float(headPos - double(p));
  for (int i = 0; i < L; ++i) ref[size_t(i)] = at(p - L + i);
  float eRef[5] = {0, 1e-12f, 1e-12f, 0, 1e-12f};   // energy of the reference at stride 1, 2 and 4
  for (int i = 0; i < L; ++i) { const float v = ref[size_t(i)] * ref[size_t(i)]; eRef[1] += v; if (i % 2 == 0) eRef[2] += v; if (i % 4 == 0) eRef[4] += v; }
  const int c0 = int(std::ceil(lo)), c1 = int(std::floor(hi)), span = c1 - c0;
  // scratch[k] = sample (write - c1 - L + k); a candidate delay c's segment starts at k = c1 - c.
  const long long base = write - c1 - L;
  for (int k = 0; k < span + L; ++k) scratch[size_t(k)] = at(base + k);
  // The coarse pass reads every fourth sample (at 48 kHz): split the history
  // into its phases so each candidate is one contiguous dot product, and take
  // each candidate's energy from running sums instead of adding it up again.
  const int S = 4 * hop, Lq = (L + S - 1) / S, total = span + L;   // every S-th sample of L
  float eRefS = 1e-12f; for (int i = 0; i < L; i += S) eRefS += ref[size_t(i)] * ref[size_t(i)];
  for (int r = 0; r < S; ++r) {
   float* ph = phase[size_t(r)].data(); double* pe = phaseEnergy[size_t(r)].data(); double acc = 0; int u = 0;
   for (int k = r; k < total; k += S, ++u) { const float v = scratch[size_t(k)]; ph[u] = v; pe[u] = acc; acc += double(v) * double(v); }
   pe[u] = acc;
  }
  for (int i = 0; i < Lq; ++i) ref4[size_t(i)] = ref[size_t(S * i)];
  const auto dot = [](const float* x, const float* y, int len) {
   float s[8] = {};
   int i = 0;
   for (; i + 8 <= len; i += 8) for (int k = 0; k < 8; ++k) s[k] += x[i + k] * y[i + k];
   for (; i < len; ++i) s[0] += x[i] * y[i];
   return ((s[0] + s[1]) + (s[2] + s[3])) + ((s[4] + s[5]) + (s[6] + s[7]));
  };
  const auto coarseAt = [&](int c) {
   const int q = c1 - c, r = q % S, u = q / S;
   const double* pe = phaseEnergy[size_t(r)].data();
   const float energy = float(pe[u + Lq] - pe[u]) + 1e-12f;
   return dot(phase[size_t(r)].data() + u, ref4.data(), Lq) / std::sqrt(eRefS * energy);
  };
  // Full resolution, for the fine climb (a handful of candidates).
  const auto correlate = [&](int c, int) {
   const float* sp = scratch.data() + (c1 - c);
   const float energy = dot(sp, sp, L) + 1e-12f;
   return dot(sp, ref.data(), L) / std::sqrt(eRef[1] * energy);
  };
  // Coarse: every other candidate, every fourth sample. The tolerance is a
  // little wider here so the fine climb, not the coarse grid, decides close calls.
  const int step = 2 * hop, count = span / step + 1;
  for (int j = 0; j < count; ++j) coarse[size_t(j)] = coarseAt(c0 + step * j);
  // A peak cut off by the low end of the range shows only its falling tail:
  // skip it, or the jump lands beside a cycle instead of on one (a -24 bend
  // came out 72 cents flat, and going up it is a rough splice).
  int start = 0;
  while (start + 1 < count && coarse[size_t(start + 1)] < coarse[size_t(start)]) ++start;
  if (start >= count - 1) start = 0;
  float best = -2; for (int j = start; j < count; ++j) best = std::max(best, coarse[size_t(j)]);
  int j = start; while (j < count && coarse[size_t(j)] < best - tolerance - .01f) ++j;
  int c = std::min(c1, c0 + step * j);
  const int floor = c0 + step * start;
  // Fine: climb to this match's own peak, then refine between samples.
  float here = correlate(c, 1);
  for (int step : {-1, 1}) {
   while (c + step >= floor && c + step <= c1) { const float next = correlate(c + step, 1); if (next <= here) break; c += step; here = next; }
  }
  float delay = float(c) - frac;
  if (c > floor && c < c1) {
   const float a = correlate(c - 1, 1), e = correlate(c + 1, 1), den = a - 2 * here + e;
   if (den < 0) delay += .5f * (a - e) / den;
  }
  corr = std::max(0.f, here);
  return delay;
 }
 std::vector<float> coarse, ref4;
 std::vector<std::vector<float>> phase;
 std::vector<std::vector<double>> phaseEnergy;
 int hop = 1;   // the search grid's unit: 1 at 44.1/48 kHz, 2 at 88.2/96, 4 at 192
};

// Shifting moves the guitar's tone with its notes: an octave down drags the
// amp's presence (2 to 5 kHz) into the mids and its lows below 60 Hz, so it
// comes out muffled and boomy; up, it loses its body and gains fizz. This puts
// back part of it on the shifted voice only, scaled by the octaves shifted and
// following every glide (flat at unison). Down: highs +13 dB an octave from
// 2 kHz, below 120 Hz -10 dB an octave. Up: below 250 Hz +12 dB an octave,
// above 3 kHz -12 dB. At most 15 dB either way. Fitted on clean, crunch and
// high-gain chains after the amp, it takes about 40% off the difference at an
// octave down and 45% at an octave up; matching it all would need 20 to 24 dB
// shelves, bring up the hiss and take away the low end an octave down is for.
class ShiftVoicing {
public:
 void prepare(double sampleRate) { rate = sampleRate; shift = 1e9f; reset(); }
 void reset() { for (auto& line : state) for (auto& band : line) band = {}; }
 void follow(float semitones) noexcept {
  if (std::abs(semitones - shift) < .05f) return;
  shift = semitones;
  const float octaves = std::abs(semitones) / 12.f;
  const float low = semitones < 0 ? -std::min(15.f, 10.f * octaves) : std::min(15.f, 12.f * octaves);
  const float high = semitones < 0 ? std::min(15.f, 13.f * octaves) : -std::min(15.f, 12.f * octaves);
  design(band[0], false, semitones < 0 ? 120. : 250., low);
  design(band[1], true, semitones < 0 ? 2000. : 3000., high);
 }
 // line 0 is the mono sum, line 1 the side.
 float process(float x, int line) noexcept {
  for (int b = 0; b < 2; ++b) {
   auto& c = band[b]; auto& z = state[size_t(line)][size_t(b)];
   const float y = c.b0 * x + z.s1; z.s1 = c.b1 * x - c.a1 * y + z.s2; z.s2 = c.b2 * x - c.a2 * y; x = y;   // transposed direct form II
  }
  return x;
 }
private:
 struct Coefficients { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
 struct State { float s1 = 0, s2 = 0; };
 double rate = 48000; float shift = 1e9f;
 std::array<Coefficients, 2> band{};
 std::array<std::array<State, 2>, 2> state{};
 void design(Coefficients& c, bool highShelf, double hz, float gainDb) const noexcept {
  const double A = std::pow(10., gainDb / 40.), w = 2 * 3.141592653589793 * std::min(hz, .45 * rate) / rate, cw = std::cos(w);
  const double alpha = std::sin(w) / 2 * std::sqrt((A + 1 / A) * (1 / .8 - 1) + 2), sA = 2 * std::sqrt(A) * alpha;   // shelf slope .8
  double b0, b1, b2, a0, a1, a2;
  if (highShelf) { b0 = A * ((A + 1) + (A - 1) * cw + sA); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - sA); a0 = (A + 1) - (A - 1) * cw + sA; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - sA; }
  else { b0 = A * ((A + 1) - (A - 1) * cw + sA); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - sA); a0 = (A + 1) + (A - 1) * cw + sA; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - sA; }
  c = {float(b0 / a0), float(b1 / a0), float(b2 / a0), float(a1 / a0), float(a2 / a0)};
 }
};
}
