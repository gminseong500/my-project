// Grand88 - modeled piano engine (JUCE-independent, header-only)
// Port of the Grand 88 web instrument: inharmonic partials, two detuned strings
// per note, hammer thump, two-stage decay, 3 velocity layers, no dampers above F6.
#pragma once
#include <vector>
#include <array>
#include <atomic>
#include <thread>
#include <cmath>
#include <cstdint>
#include <random>
#include <algorithm>

namespace grand88 {

constexpr int kLowNote = 21, kHighNote = 108, kNumNotes = 88, kNumLayers = 3, kMaxVoices = 64;
constexpr int kFirstUndampedNote = 89; // F6 and above ring like a real piano
constexpr double kPi = 3.14159265358979323846;

struct Params {
    float release = 0.25f;  // seconds (time to near-silence ~ release)
    float touch   = 1.0f;   // velocity curve exponent
    float width   = 0.6f;   // stereo spread by pitch
    float tuneA4  = 440.0f; // Hz
};

// One pre-rendered note, stored as int16 to keep memory reasonable.
struct NoteTable {
    std::vector<int16_t> data;
    float scale = 1.0f / 32767.0f;
};

class PianoEngine {
public:
    PianoEngine() = default;
    ~PianoEngine() { stopRendering(); }

    // Call from prepareToPlay (audio not running). Starts background rendering.
    void prepare(double sampleRate) {
        stopRendering();
        for (auto& v : voices) v.active = false;
        if (sampleRate == sr && allReady()) return;
        sr = sampleRate;
        for (auto& r : ready) r.store(false, std::memory_order_relaxed);
        abortFlag.store(false);
        renderThread = std::thread([this] { renderAll(); });
    }

    void stopRendering() {
        abortFlag.store(true);
        if (renderThread.joinable()) renderThread.join();
    }

    bool allReady() const {
        for (auto& r : ready) if (!r.load(std::memory_order_acquire)) return false;
        return true;
    }
    float renderProgress() const { return (float)renderedCount.load() / (float)(kNumNotes * kNumLayers); }

    void setParams(const Params& p) { params = p; }

    void noteOn(int note, float velocity01) {
        if (note < kLowNote || note > kHighNote) return;
        float v = std::clamp(velocity01, 0.02f, 1.0f);
        float vc = std::pow(v, params.touch);
        int layer = vc < 0.4f ? 0 : (vc < 0.75f ? 1 : 2);
        const NoteTable* t = pickTable(note, layer);
        if (!t) return; // still rendering (only for the first seconds after load)

        for (auto& vo : voices) if (vo.active && vo.note == note) startRelease(vo, 0.06f);

        Voice* slot = nullptr;
        for (auto& vo : voices) if (!vo.active) { slot = &vo; break; }
        if (!slot) { // steal oldest
            slot = &voices[0];
            for (auto& vo : voices) if (vo.age < slot->age) slot = &vo;
        }
        Voice& vo = *slot;
        vo.active = true; vo.note = note; vo.table = t; vo.pos = 0.0;
        vo.gain = (0.12f + 0.88f * vc) * 0.55f;
        vo.env = 1.0f; vo.releasing = false; vo.relCoef = 1.0f;
        vo.age = ++ageCounter;
        float pan = std::clamp((note - 64) / 44.0f * params.width, -1.0f, 1.0f);
        float x = (pan + 1.0f) * 0.5f * (float)kPi * 0.5f;
        vo.panL = std::cos(x); vo.panR = std::sin(x);

        held[note - kLowNote] = true;
        pending[note - kLowNote] = false;
    }

    void noteOff(int note) {
        if (note < kLowNote || note > kHighNote) return;
        held[note - kLowNote] = false;
        if (sustainDown) { pending[note - kLowNote] = true; return; }
        releaseNote(note);
    }

    void setSustain(bool down) {
        if (down == sustainDown) return;
        sustainDown = down;
        if (!down) {
            for (int i = 0; i < kNumNotes; ++i)
                if (pending[i]) { pending[i] = false; if (!held[i]) releaseNote(i + kLowNote); }
        }
    }
    bool isSustainDown() const { return sustainDown; }

    void allNotesOff() {
        for (auto& vo : voices) if (vo.active) startRelease(vo, 0.05f);
        held.fill(false); pending.fill(false); sustainDown = false;
    }

    int activeVoices() const {
        int n = 0; for (auto& v : voices) n += v.active ? 1 : 0; return n;
    }

    // Adds into L/R (does not clear).
    void render(float* L, float* R, int numSamples) {
        const double rate = params.tuneA4 / 440.0;
        for (auto& vo : voices) {
            if (!vo.active) continue;
            const int16_t* d = vo.table->data.data();
            const int len = (int)vo.table->data.size();
            const float sc = vo.table->scale * vo.gain;
            for (int i = 0; i < numSamples; ++i) {
                int ip = (int)vo.pos;
                if (ip + 1 >= len) { vo.active = false; break; }
                float fr = (float)(vo.pos - ip);
                float s = (d[ip] + (d[ip + 1] - d[ip]) * fr) * sc * vo.env;
                L[i] += s * vo.panL; R[i] += s * vo.panR;
                vo.pos += rate;
                if (vo.releasing) {
                    vo.env *= vo.relCoef;
                    if (vo.env < 1.0e-4f) { vo.active = false; break; }
                }
            }
        }
    }

private:
    struct Voice {
        bool active = false, releasing = false;
        int note = 0; uint64_t age = 0;
        const NoteTable* table = nullptr;
        double pos = 0.0;
        float gain = 1, env = 1, relCoef = 1, panL = 0.7f, panR = 0.7f;
    };

    void startRelease(Voice& v, float seconds) {
        // matches WebAudio setTargetAtTime(0, t, seconds/4)
        float tc = std::max(0.002f, seconds / 4.0f);
        v.releasing = true;
        v.relCoef = std::exp(-1.0f / (float)(tc * sr));
    }
    void releaseNote(int note) {
        if (note >= kFirstUndampedNote) return;
        for (auto& vo : voices) if (vo.active && vo.note == note && !vo.releasing) startRelease(vo, params.release);
    }

    const NoteTable* pickTable(int note, int layer) const {
        int n = note - kLowNote;
        static const int order[3][3] = {{0, 1, 2}, {1, 2, 0}, {2, 1, 0}};
        for (int k = 0; k < 3; ++k) {
            int l = order[layer][k];
            if (ready[n * kNumLayers + l].load(std::memory_order_acquire)) return &tables[n * kNumLayers + l];
        }
        return nullptr;
    }

    void renderAll() {
        renderedCount.store(0);
        // middle layer first, from middle C outwards, then the other layers
        std::vector<int> jobs;
        const int layerOrder[3] = {1, 2, 0};
        for (int L : layerOrder)
            for (int d = 0; d <= 48; ++d)
                for (int m : {60 + d, 59 - d})
                    if (m >= kLowNote && m <= kHighNote) jobs.push_back((m - kLowNote) * kNumLayers + L);
        std::atomic<size_t> next { 0 };
        auto worker = [&] {
            for (;;) {
                size_t j = next.fetch_add(1);
                if (j >= jobs.size() || abortFlag.load()) return;
                int idx = jobs[j];
                renderNote(idx / kNumLayers + kLowNote, idx % kNumLayers, tables[idx]);
                ready[idx].store(true, std::memory_order_release);
                renderedCount.fetch_add(1);
            }
        };
        unsigned hw = std::thread::hardware_concurrency();
        int nThreads = (int)std::clamp(hw > 1 ? hw - 1 : 1u, 1u, 4u);
        std::vector<std::thread> pool;
        for (int i = 1; i < nThreads; ++i) pool.emplace_back(worker);
        worker();
        for (auto& t : pool) t.join();
    }

public:
    // Exposed for testing. Synthesises one note into a table.
    void renderNote(int m, int layer, NoteTable& out) const {
        static const float LAY[3] = {0.30f, 0.62f, 0.95f};
        const double f = 440.0 * std::pow(2.0, (m - 69) / 12.0);
        const double vel = LAY[layer];
        const double dur = std::min(8.0, std::max(2.0, 7.0 * std::pow(261.6 / f, 0.5)));
        const int n = (int)(dur * sr);
        std::vector<float> o((size_t)n, 0.0f);
        std::mt19937 rng((uint32_t)(m * 31 + layer * 7 + 12345));
        std::uniform_real_distribution<double> U(0.0, 1.0);

        const double B = 6e-5 * std::exp(0.036 * (m - 21));
        const double tau0 = std::min(14.0, std::max(0.7, 5.0 * std::pow(261.6 / f, 0.6)));
        const double p = 2.05 - 1.15 * vel;
        const double det = (0.0004 + 0.0008 * U(rng)) * (m > 40 ? 1.0 : 0.5);
        const double hp = 1.0 / 7.3;
        const int maxN = m < 40 ? 64 : m < 60 ? 40 : m < 80 ? 24 : 12;

        for (int k = 1; k <= maxN; ++k) {
            const double fk = k * f * std::sqrt(1.0 + B * k * k);
            if (fk > sr * 0.42) break;
            double a = std::fabs(std::sin(k * kPi * hp)) / std::pow((double)k, p);
            if (k == 1 && m < 45) a *= 0.6;
            const double tau = tau0 / (1.0 + 0.09 * (k - 1) * std::pow(f / 180.0, 0.35) + 0.002 * fk / 100.0);
            const int lenK = std::min(n, (int)(tau * 6.5 * sr));
            for (int s = 0; s < 2; ++s) {
                const double w = 2.0 * kPi * fk * (1.0 + (s ? det : -det) * (1.0 + 0.15 * k)) / sr;
                const double c = std::cos(w), sn = std::sin(w);
                const double ph = U(rng) * 2.0 * kPi;
                double x = std::cos(ph), y = std::sin(ph);
                double e1 = 0.62 * a / 2.0, e2 = 0.38 * a / 2.0;
                const double k1 = std::exp(-1.0 / (tau * 0.17 * sr)), k2 = std::exp(-1.0 / (tau * sr));
                for (int i = 0; i < lenK; ++i) {
                    o[i] += (float)(y * (e1 + e2));
                    const double nx = x * c - y * sn; y = x * sn + y * c; x = nx;
                    e1 *= k1; e2 *= k2;
                }
            }
        }
        // hammer thump
        double lp = 0.0;
        const double hc = std::min(0.9, f * (2.0 + 6.0 * vel) / sr * 6.28);
        const int hn = (int)(sr * 0.05);
        const double ha = 0.05 + 0.18 * vel;
        for (int i = 0; i < hn && i < n; ++i) {
            lp += ((U(rng) * 2.0 - 1.0) - lp) * hc;
            o[i] += (float)(lp * ha * std::exp(-i / (sr * 0.009)));
        }
        // attack shaping
        const double at = sr * (0.0008 + 0.002 * (1.0 - vel));
        for (int i = 0; i < at * 6 && i < n; ++i) o[i] *= (float)(1.0 - std::exp(-i / at));
        // end fade
        const int fo = (int)(sr * 0.25);
        for (int i = 0; i < fo && i < n; ++i) o[n - 1 - i] *= (float)i / fo;
        // normalise on the attack
        float pk = 0.0f;
        for (int i = 0; i < std::min(n, (int)(sr * 0.3)); ++i) pk = std::max(pk, std::fabs(o[i]));
        float g = 0.42f / (pk > 0 ? pk : 1.0f) * (m > 84 ? 1.0f - (m - 84) / 60.0f : 1.0f);

        // store as int16; scale so that full range = 0.5 (headroom above 0.42)
        out.data.resize((size_t)n);
        const float toInt = 32767.0f / 0.5f;
        for (int i = 0; i < n; ++i) {
            float v = std::clamp(o[i] * g * toInt, -32767.0f, 32767.0f);
            out.data[i] = (int16_t)std::lrint(v);
        }
        out.scale = 0.5f / 32767.0f;
    }

    double sr = 0.0;
private:
    Params params;
    std::array<NoteTable, kNumNotes * kNumLayers> tables;
    std::array<std::atomic<bool>, kNumNotes * kNumLayers> ready {};
    std::array<Voice, kMaxVoices> voices;
    std::array<bool, kNumNotes> held {}, pending {};
    bool sustainDown = false;
    uint64_t ageCounter = 0;
    std::thread renderThread;
    std::atomic<bool> abortFlag { false };
    std::atomic<int> renderedCount { 0 };
};

// Simple RBJ biquad for the tone control
struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void highShelf(double sr, double f, double gainDb) {
        double A = std::pow(10.0, gainDb / 40.0), w = 2 * kPi * f / sr, cs = std::cos(w), sn = std::sin(w);
        double al = sn / 2 * std::sqrt(2.0); // S = 1
        double sa = 2 * std::sqrt(A) * al;
        double a0 = (A + 1) - (A - 1) * cs + sa;
        b0 = (float)(A * ((A + 1) + (A - 1) * cs + sa) / a0);
        b1 = (float)(-2 * A * ((A - 1) + (A + 1) * cs) / a0);
        b2 = (float)(A * ((A + 1) + (A - 1) * cs - sa) / a0);
        a1 = (float)(2 * ((A - 1) - (A + 1) * cs) / a0);
        a2 = (float)(((A + 1) - (A - 1) * cs - sa) / a0);
    }
    void lowPass(double sr, double f, double q) {
        f = std::min(f, sr * 0.45);
        double w = 2 * kPi * f / sr, cs = std::cos(w), al = std::sin(w) / (2 * q), a0 = 1 + al;
        b0 = (float)((1 - cs) / 2 / a0); b1 = (float)((1 - cs) / a0); b2 = b0;
        a1 = (float)(-2 * cs / a0); a2 = (float)((1 - al) / a0);
    }
    inline float process(float x) {
        float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y;
    }
    void reset() { z1 = z2 = 0; }
};

} // namespace grand88
