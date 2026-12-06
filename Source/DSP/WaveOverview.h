#pragma once

// Modelo da visao geral em forma de onda, bloqueada ao compasso de 16 passos.
// Le de forma passiva o anel de saida e as fronteiras de passo registadas pelo SpectrumTap
// e coloca cada amostra na coluna que corresponde a sua posicao no compasso. A cada volta
// as colunas sao reescritas da esquerda para a direita; as que ainda nao foram reescritas
// mantem o desenho da volta anterior. Nao altera o audio nem o motor. Sem dependencias do JUCE.

#include "SpectrumTap.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ReplicantTR8S {

class WaveOverviewModel {
public:
    static constexpr int kSteps = 16;
    static constexpr int kColsPerStep = 8;
    static constexpr int kCols = kSteps * kColsPerStep;

    WaveOverviewModel() { clear(); }

    void clear() {
        peak.fill(0.0f);
        rms.fill(0.0f);
        sumSq.fill(0.0);
        count.fill(0);
        fresh.fill(false);
        stepLen.fill(0.0);
        curStep = -1;
        lastCol = -1;
        playPos = -1.0f;
        pending.clear();
        pendHead = 0;
    }

    // Chamar periodicamente na thread da interface (cerca de 30 vezes por segundo).
    // nominalStepSamples: duracao nominal de um passo (1/16) em amostras, a partir do andamento.
    void update(const SpectrumTap& tap, double nominalStepSamples) {
        const uint32_t w = tap.getWriteIndex();
        if (!initialised) {
            lastW = w;
            evRead = tap.getEventCount();
            initialised = true;
            return;
        }

        uint32_t n = w - lastW;
        if (n > static_cast<uint32_t>(SpectrumTap::kRing / 2)) {
            // A interface ficou parada tempo demais: descarta o excesso e recomeca o encadeamento
            lastW = w - static_cast<uint32_t>(SpectrumTap::kRing / 4);
            n = static_cast<uint32_t>(SpectrumTap::kRing / 4);
        }

        const uint32_t ec = tap.getEventCount();
        if (ec - evRead > static_cast<uint32_t>(SpectrumTap::kEventRing - 16))
            evRead = ec - static_cast<uint32_t>(SpectrumTap::kEventRing - 16);
        while (evRead != ec) {
            Event e;
            if (tap.readEvent(evRead, e.sample, e.step))
                pending.push_back(e);
            ++evRead;
        }

        nominal = nominalStepSamples > 16.0 ? nominalStepSamples : 16.0;
        buf.resize(n);
        if (n > 0)
            tap.copyRange(lastW, buf.data(), static_cast<int>(n));

        for (uint32_t i = 0; i < n; ++i) {
            const uint32_t idx = lastW + i;
            while (pendHead < pending.size() && static_cast<int32_t>(pending[pendHead].sample - idx) <= 0)
                applyEvent(pending[pendHead++]);
            if (curStep < 0)
                continue;
            placeSample(buf[i], idx);
        }

        // Eventos ainda no futuro ficam em espera; os consumidos sao descartados
        if (pendHead > 0) {
            pending.erase(pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(pendHead));
            pendHead = 0;
        }
        lastW = w;
    }

    float getPeak(int c) const { return peak[static_cast<size_t>(c)]; }
    float getRms(int c) const { return rms[static_cast<size_t>(c)]; }
    bool isFresh(int c) const { return fresh[static_cast<size_t>(c)]; }
    // Posicao da cabeca de leitura no compasso (0 a 1); negativa se parado
    float getPlayPosition() const { return curStep < 0 ? -1.0f : playPos; }
    int getCurrentStep() const { return curStep; }

private:
    struct Event {
        uint32_t sample = 0;
        int step = -1;
    };

    void applyEvent(const Event& e) {
        if (e.step < 0) {
            curStep = -1;
            playPos = -1.0f;
            return;
        }
        if (curStep >= 0) {
            const double measured = static_cast<double>(e.sample - stepStart);
            if (measured > 0.4 * nominal && measured < 2.0 * nominal) {
                double& L = stepLen[static_cast<size_t>(curStep)];
                L = L > 0.0 ? 0.5 * L + 0.5 * measured : measured;
            }
        } else {
            // Arranque: nova volta
            fresh.fill(false);
            lastCol = -1;
        }
        curStep = e.step & (kSteps - 1);
        stepStart = e.sample;
    }

    void placeSample(float x, uint32_t idx) {
        double len = stepLen[static_cast<size_t>(curStep)];
        if (len <= 0.0)
            len = nominal;
        double frac = static_cast<double>(idx - stepStart) / len;
        frac = std::min(0.999, std::max(0.0, frac));
        const double pos = (static_cast<double>(curStep) + frac) / kSteps;
        playPos = static_cast<float>(pos);
        const int col = std::min(kCols - 1, static_cast<int>(pos * kCols));

        if (col != lastCol) {
            if (lastCol >= 0 && col < lastCol - kCols / 2)
                fresh.fill(false); // deu a volta ao compasso
            if (lastCol >= 0 && col > lastCol + 1 && col - lastCol < kCols / 2) {
                for (int c = lastCol + 1; c < col; ++c)
                    resetColumn(c);
            }
            resetColumn(col);
            lastCol = col;
        }
        const size_t c = static_cast<size_t>(col);
        const float a = std::fabs(x);
        if (a > peak[c])
            peak[c] = a;
        sumSq[c] += static_cast<double>(x) * x;
        ++count[c];
        rms[c] = static_cast<float>(std::sqrt(sumSq[c] / count[c]));
    }

    void resetColumn(int col) {
        const size_t c = static_cast<size_t>(col);
        peak[c] = 0.0f;
        rms[c] = 0.0f;
        sumSq[c] = 0.0;
        count[c] = 0;
        fresh[c] = true;
    }

    std::array<float, kCols> peak {};
    std::array<float, kCols> rms {};
    std::array<double, kCols> sumSq {};
    std::array<int, kCols> count {};
    std::array<bool, kCols> fresh {};
    std::array<double, kSteps> stepLen {};

    std::vector<float> buf;
    std::vector<Event> pending;
    size_t pendHead = 0;

    bool initialised = false;
    uint32_t lastW = 0;
    uint32_t evRead = 0;
    uint32_t stepStart = 0;
    double nominal = 5000.0;
    int curStep = -1;
    int lastCol = -1;
    float playPos = -1.0f;
};

} // namespace ReplicantTR8S
