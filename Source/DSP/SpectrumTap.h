#pragma once

// Leitura passiva do sinal de saida para o medidor de espetro da interface.
// Nao altera o audio: a thread de audio so copia amostras para um anel; a analise
// (FFT e bandas) corre na thread da interface. Sem dependencias do JUCE.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ReplicantTR8S {

class SpectrumTap {
public:
    static constexpr int kRing = 32768;   // potencia de 2 (cerca de 0,7 s a 48 kHz)
    static constexpr int kEventRing = 256; // potencia de 2

    void setSampleRate(double sr) noexcept { sampleRate.store(sr > 1000.0 ? sr : 44100.0, std::memory_order_relaxed); }
    double getSampleRate() const noexcept { return sampleRate.load(std::memory_order_relaxed); }

    // Thread de audio: copia a soma mono (L+R)/2 para o anel. Sem alocacoes nem bloqueios.
    void push(const float* left, const float* right, int numSamples) noexcept {
        if (left == nullptr || numSamples <= 0)
            return;
        uint32_t w = writeIdx.load(std::memory_order_relaxed);
        for (int i = 0; i < numSamples; ++i) {
            const float s = right != nullptr ? 0.5f * (left[i] + right[i]) : left[i];
            ring[static_cast<size_t>((w + static_cast<uint32_t>(i)) & (kRing - 1))].store(s, std::memory_order_relaxed);
        }
        writeIdx.store(w + static_cast<uint32_t>(numSamples), std::memory_order_release);
    }

    // Indice (contador que da a volta) da proxima amostra a escrever.
    uint32_t getWriteIndex() const noexcept { return writeIdx.load(std::memory_order_acquire); }

    // Thread da interface: copia n amostras a partir do indice absoluto 'from' (n <= kRing / 2).
    void copyRange(uint32_t from, float* dest, int n) const noexcept {
        for (int i = 0; i < n; ++i)
            dest[i] = ring[static_cast<size_t>((from + static_cast<uint32_t>(i)) & (kRing - 1))].load(std::memory_order_relaxed);
    }

    // Thread de audio: regista a fronteira de um passo do sequenciador (step < 0 = paragem).
    // Deve ser chamado ANTES de push() do mesmo bloco. So le o estado do motor; nao o altera.
    void pushStepEvent(uint32_t sampleIdx, int step) noexcept {
        const uint32_t e = eventIdx.load(std::memory_order_relaxed);
        events[static_cast<size_t>(e & (kEventRing - 1))].store(
            (static_cast<uint64_t>(sampleIdx) << 8) | static_cast<uint64_t>(static_cast<uint8_t>(step + 1)), std::memory_order_relaxed);
        eventIdx.store(e + 1, std::memory_order_release);
    }

    // Thread de audio: deduz as fronteiras de passo de um bloco a partir da leitura do passo antes e depois
    // de o motor processar. A resolucao temporal e a de um bloco de audio (menos de 1 px na interface).
    void noteBlock(uint32_t blockStart, int numSamples, bool running, int stepBefore, int stepAfter) noexcept {
        if (!running) {
            if (lastRunning) {
                pushStepEvent(blockStart, -1);
                lastRunning = false;
            }
            return;
        }
        if (!lastRunning) {
            pushStepEvent(blockStart, stepBefore);
            lastRunning = true;
        }
        if (stepAfter != stepBefore)
            pushStepEvent(blockStart + static_cast<uint32_t>(numSamples / 2), stepAfter);
    }

    uint32_t getEventCount() const noexcept { return eventIdx.load(std::memory_order_acquire); }

    // Thread da interface: le o evento numero 'number' (contador absoluto). Devolve false se ja foi sobrescrito.
    bool readEvent(uint32_t number, uint32_t& sampleIdx, int& step) const noexcept {
        if (getEventCount() - number > static_cast<uint32_t>(kEventRing - 8))
            return false;
        const uint64_t v = events[static_cast<size_t>(number & (kEventRing - 1))].load(std::memory_order_relaxed);
        sampleIdx = static_cast<uint32_t>(v >> 8);
        step = static_cast<int>(v & 0xffu) - 1;
        return true;
    }

    // Thread da interface: copia as ultimas n amostras (n <= kRing), da mais antiga para a mais recente.
    void copyLatest(float* dest, int n) const noexcept {
        const uint32_t w = writeIdx.load(std::memory_order_acquire);
        const uint32_t start = w - static_cast<uint32_t>(n);
        for (int i = 0; i < n; ++i)
            dest[i] = ring[static_cast<size_t>((start + static_cast<uint32_t>(i)) & (kRing - 1))].load(std::memory_order_relaxed);
    }

private:
    std::array<std::atomic<float>, kRing> ring {};
    std::atomic<uint32_t> writeIdx { 0 };
    std::array<std::atomic<uint64_t>, kEventRing> events {};
    std::atomic<uint32_t> eventIdx { 0 };
    bool lastRunning = false; // estado so da thread de audio
    std::atomic<double> sampleRate { 44100.0 };
};

// Analise em 10 bandas: 50, 100, 150, 250, 500, 750 Hz, 1, 2, 4 kHz e HIGH.
class SpectrumAnalyser {
public:
    static constexpr int kFft = 4096;
    static constexpr int kBands = 10;

    SpectrumAnalyser() : window(kFft), re(kFft), im(kFft), cosTab(kFft / 2), sinTab(kFft / 2), rev(kFft) {
        const double pi = 3.14159265358979323846;
        for (int i = 0; i < kFft; ++i)
            window[static_cast<size_t>(i)] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * pi * i / kFft));
        for (int i = 0; i < kFft / 2; ++i) {
            cosTab[static_cast<size_t>(i)] = static_cast<float>(std::cos(2.0 * pi * i / kFft));
            sinTab[static_cast<size_t>(i)] = static_cast<float>(-std::sin(2.0 * pi * i / kFft));
        }
        int bits = 0;
        while ((1 << bits) < kFft) ++bits;
        for (int i = 0; i < kFft; ++i) {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev[static_cast<size_t>(i)] = r;
        }
    }

    // Limites das bandas em Hz (11 valores)
    static constexpr std::array<double, kBands + 1> kEdges = { 30.0, 75.0, 125.0, 200.0, 375.0, 625.0, 875.0, 1500.0, 3000.0, 6000.0, 20000.0 };

    // Devolve o nivel de cada banda em dBFS (aprox.); o chamador converte para escala visual.
    void computeDb(const SpectrumTap& tap, std::array<float, kBands>& outDb) {
        std::vector<float>& buf = scratch;
        buf.resize(static_cast<size_t>(kFft));
        tap.copyLatest(buf.data(), kFft);
        for (int i = 0; i < kFft; ++i) {
            re[static_cast<size_t>(rev[static_cast<size_t>(i)])] = buf[static_cast<size_t>(i)] * window[static_cast<size_t>(i)];
            im[static_cast<size_t>(rev[static_cast<size_t>(i)])] = 0.0f;
        }
        fft();

        const double sr = tap.getSampleRate();
        const double binHz = sr / kFft;
        const double nyq = 0.5 * sr;
        for (int b = 0; b < kBands; ++b) {
            const double lo = kEdges[static_cast<size_t>(b)];
            const double hi = std::min(kEdges[static_cast<size_t>(b + 1)], nyq * 0.98);
            int k0 = std::max(1, static_cast<int>(std::ceil(lo / binHz)));
            int k1 = std::min(kFft / 2 - 1, static_cast<int>(std::floor(hi / binHz)));
            if (k1 < k0) k1 = k0;
            double energy = 0.0;
            for (int k = k0; k <= k1; ++k) {
                const double mag = std::sqrt(static_cast<double>(re[static_cast<size_t>(k)]) * re[static_cast<size_t>(k)]
                                           + static_cast<double>(im[static_cast<size_t>(k)]) * im[static_cast<size_t>(k)]);
                const double a = mag * 4.0 / kFft; // amplitude de uma sinusoide com janela de Hann
                energy += a * a;
            }
            outDb[static_cast<size_t>(b)] = static_cast<float>(10.0 * std::log10(energy + 1.0e-12));
        }
    }

private:
    void fft() {
        for (int len = 2; len <= kFft; len <<= 1) {
            const int half = len >> 1;
            const int step = kFft / len;
            for (int i = 0; i < kFft; i += len) {
                for (int j = 0; j < half; ++j) {
                    const float wr = cosTab[static_cast<size_t>(j * step)];
                    const float wi = sinTab[static_cast<size_t>(j * step)];
                    const size_t a = static_cast<size_t>(i + j);
                    const size_t c = static_cast<size_t>(i + j + half);
                    const float tr = re[c] * wr - im[c] * wi;
                    const float ti = re[c] * wi + im[c] * wr;
                    re[c] = re[a] - tr;
                    im[c] = im[a] - ti;
                    re[a] += tr;
                    im[a] += ti;
                }
            }
        }
    }

    std::vector<float> window, re, im, cosTab, sinTab, scratch;
    std::vector<int> rev;
};

} // namespace ReplicantTR8S
