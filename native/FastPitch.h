#pragma once
#include <algorithm>
#include <cmath>
#include <array>
#include <vector>
namespace monolith {
// Low-latency transpose: the time-domain shifter from Spectre's BANSHEE, made
// stereo. A read head plays the recent input back faster (up) or slower
// (down); when it runs out of room it jumps to the delay whose recent waveform
// best matches (on the sum of the channels, so both channels jump together
// and stay coherent) under a crossfade whose gain follows the match.
// Its delay wanders between about 3 and 26 ms instead of the spectral
// transposer's fixed 53 ms; a new pick going down restarts the head on the
// pick under a 4 ms fade, so the attack is never late or smeared.
class FastPitch {
public:
 // How much waveform a splice is matched on: 16 ms, longer than a low power
 // chord's common period (27 ms for drop D's root and fifth is two root cycles,
 // and 8 ms let a one-cycle jump through that flipped the fifth's phase).
 float matchMs = 16;
 void prepare(double sampleRate) {
  rate = sampleRate;
  const auto ms = [&](double m) { return float(sampleRate * m / 1000.); };
  W = ms(26); Wmax = ms(60); Fmax = int(ms(10)); L = std::max(16, int(ms(matchMs))); lead = int(ms(4));
  size = 1; while (size < int(Wmax) + L + 64) size <<= 1;
  mask = size - 1;
  buffer.assign(size_t(size), 0.f); for (auto& l : lines) l.assign(size_t(size), 0.f); scratch.assign(size_t(size), 0.f); ref.assign(size_t(L), 0.f); coarse.assign(size_t(size / 2 + 1), 0.f); ref4.assign(size_t(L + 2), 0.f);
  // The search's grid is in samples at 48 kHz: at 88.2 kHz and up it
  // keeps its 48 kHz spacing (every hop-th sample), so a search costs the
  // same at any rate instead of growing with its square.
  hop = std::max(1, int(std::lround(sampleRate / 48000.)));
  const int stride = 4 * hop;
  phase.assign(size_t(stride), std::vector<float>(size_t(size / stride + 2), 0.f));
  phaseEnergy.assign(size_t(stride), std::vector<double>(size_t(size / stride + 3), 0.));
  kw = float(1. - std::exp(-1. / (0.010 * sampleRate)));
  const auto k = [&](double seconds) { return float(1. - std::exp(-1. / (seconds * sampleRate))); };
  hpCoeff = float(std::exp(-2 * 3.141592653589793 * 250 / sampleRate)); fastAttack = k(.0005); fastRelease = k(.015); slowK = k(.05);
  floorFall = k(.05); floorRise = k(3.); refractory = int(.09 * sampleRate);
  setGlide(20);
  reset();
 }
 void reset() {
  std::fill(buffer.begin(), buffer.end(), 0.f); for (auto& l : lines) std::fill(l.begin(), l.end(), 0.f);
  for (auto& z : zs) z = {0, 0}; cold = true;
  hp = lastIn = fast = slow = 0; floor = 1e-4f; wait = 0;
  write = 0; n = 0; retry = 0; d = W * .5f; fading = false; Jlast = .4f * W;
  glided = 0; wet = 0; coeffRatio = 0; loud = 0; splices = poor = attacks = 0;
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
 // After reset and snapTo: fill the lines with the input just before an
 // engage (history(c, j) is channel c, j samples ago), so the head starts on
 // the note already ringing instead of reading silence for its first 13 ms.
 template <class History> void prime(int count, History&& history) noexcept {
  count = std::min(count, size - 1);
  const float r = std::exp2(glided / 12.f);
  if (r > 1.f) coefficients(r);
  for (int j = count; j >= 1; --j) {
   const float x0 = history(0, j), x1 = history(1, j);
   const size_t w = size_t((write - j + 1) & mask);
   if (r > 1.f) {
    if (cold) { const float k = 1 / (1 + a1 + a2); zs[2] = {.5f * (x0 + x1) * k, .5f * (x0 + x1) * k}; zs[0] = {x0 * k, x0 * k}; zs[1] = {x1 * k, x1 * k}; cold = false; }
    buffer[w] = antialias(.5f * (x0 + x1), zs[2]); lines[0][w] = antialias(x0, zs[0]); lines[1][w] = antialias(x1, zs[1]);
   } else { buffer[w] = .5f * (x0 + x1); lines[0][w] = x0; lines[1][w] = x1; }
  }
 }
 // Both channels, in place: the shifted signal, coherent across the channels.
 void process(float* const* data, int count, float semitones) noexcept {
  for (int i = 0; i < count; ++i) {
   const float x0 = data[0][i], x1 = data[1][i];
   glided += (semitones - glided) * kg;
   if (std::abs(semitones - glided) < .01f) glided = semitones;
   const float r = std::exp2(glided / 12.f), speed = 1.f - r;   // change of delay per sample
   ++write;
   const size_t w = size_t(write & mask);
   if (r > 1.f) {
    coefficients(r);
    // Starting cold, the filters start as if the input had always been there
    // (from zero their first output was a step, a click on going up).
    if (cold) { const float k = 1 / (1 + a1 + a2); zs[2] = {.5f * (x0 + x1) * k, .5f * (x0 + x1) * k}; zs[0] = {x0 * k, x0 * k}; zs[1] = {x1 * k, x1 * k}; cold = false; }
    buffer[w] = antialias(.5f * (x0 + x1), zs[2]); lines[0][w] = antialias(x0, zs[0]); lines[1][w] = antialias(x1, zs[1]);
   }
   else { cold = true; buffer[w] = .5f * (x0 + x1); lines[0][w] = x0; lines[1][w] = x1; }
   loud = std::max(std::abs(buffer[w]), loud * .9997f); ++sincePick;
   if (listen(buffer[w])) attack();
   if (!fading && std::abs(speed) > 1e-6f && n >= retry) splice(speed);
   float y[2];
   for (int c = 0; c < 2; ++c) {
    if (fading) {
     const float t = 1.f - float(fade) / float(fadeLength);
     const float in = .5f - .5f * std::cos(3.14159265f * t), out = 1.f - in;
     const float norm = std::sqrt(out * out + in * in + 2.f * match * out * in);   // flat level however well they match
     y[c] = (out * read(lines[size_t(c)], old) + in * read(lines[size_t(c)], d)) / std::max(norm, 1e-6f);
    } else y[c] = read(lines[size_t(c)], d);
   }
   if (fading) { old = std::clamp(old + speed, D0, Wmax); if (--fade <= 0) fading = false; }
   d = std::clamp(d + speed, D0, Wmax);
   // At 0 semitones it is the input, with no delay.
   const float target = std::abs(semitones) > .02f || std::abs(glided) > .02f ? 1.f : 0.f;
   wet += (target - wet) * kw;
   if (target == 0.f && wet < 1e-4f) wet = 0; else if (target == 1.f && wet > .9999f) wet = 1;
   ++n;
   data[0][i] = wet == 0.f ? x0 : x0 + (y[0] - x0) * wet;
   data[1][i] = wet == 0.f ? x1 : x1 + (y[1] - x1) * wet;
  }
 }
 float delayMilliseconds() const noexcept { return float(d / rate * 1000.); }
 float wetness() const noexcept { return wet; }
 float currentShift() const noexcept { return glided; }

private:
 double rate = 48000;
 float W = 1248, Wmax = 2880, D0 = 3;   // usual and longest head delay; closest a head may read (Hermite looks two ahead)
 int Fmax = 480, L = 384, lead = 192;
 int size = 4096, mask = 4095;
 std::vector<float> buffer, scratch, ref;   // buffer: the channels' sum, which the splices are found on
 std::array<std::vector<float>, 2> lines;
 struct Z { float z1, z2; }; std::array<Z, 3> zs{}; bool cold = true;   // the anti-alias filters have no history yet
 float hpCoeff = .97f, fastAttack = .04f, fastRelease = .0014f, slowK = .0004f, floorFall = .0004f, floorRise = 7e-6f;
 float hp = 0, lastIn = 0, fast = 0, slow = 0, floor = 1e-4f; int wait = 0, refractory = 4320;
 long long write = 0, n = 0, retry = 0;
 float loud = 0, d = 624, old = 0, match = 0, Jlast = 500, glided = 0, wet = 0, kg = .001f, kw = .002f;
 int fade = 0, fadeLength = 1; bool fading = false;
 float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, coeffRatio = 0;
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
 void coefficients(float r) noexcept {
  if (std::abs(r - coeffRatio) <= .01f) return;
  coeffRatio = r;
  const double fc = std::min(.45 * rate / r, .45 * rate), w = 2 * 3.141592653589793 * fc / rate, alpha = std::sin(w) / (2 * .7071), c = std::cos(w), a0 = 1 + alpha;
  b0 = float((1 - c) / 2 / a0); b1 = float((1 - c) / a0); b2 = b0; a1 = float(-2 * c / a0); a2 = float((1 - alpha) / a0);
 }
 float antialias(float x, Z& z) const noexcept {
  const float v = x - a1 * z.z1 - a2 * z.z2, y = b0 * v + b1 * z.z1 + b2 * z.z2;   // direct form II
  z.z2 = z.z1; z.z1 = v; return y;
 }
 // A pick: a jump of 3.5 dB in the top end over its last 50 ms, above the noise floor (Spectre's AUTO ears).
 bool listen(float x) noexcept {
  hp = hpCoeff * (hp + x - lastIn); lastIn = x;
  const float a = std::abs(hp);
  fast += (a - fast) * (a > fast ? fastAttack : fastRelease);
  slow += (fast - slow) * slowK;
  floor += (fast - floor) * (fast < floor ? floorFall : floorRise); floor = std::max(floor, 1e-6f);
  const float threshold = std::max(6e-4f, 4 * floor);
  if (wait > 0) { --wait; return false; }
  if (fast > threshold && fast > 1.5f * slow + threshold * .25f) { slow = std::max(slow, fast); wait = refractory; return true; }
  return false;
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
}
