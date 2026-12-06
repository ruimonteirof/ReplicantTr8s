#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"
#include "../DSP/SpectrumTap.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace ReplicantTR8S {

// Medidor de nivel por bandas de frequencia (50 Hz a HIGH) em LEDs segmentados.
// Le a saida do plugin de forma passiva atraves do SpectrumTap; nao interfere com o audio.
class TR8SSpectrumMeter : public juce::Component, private juce::Timer {
public:
    explicit TR8SSpectrumMeter(ReplicantTR8SAudioProcessor& proc) : processor(proc) {
        setInterceptsMouseClicks(false, false);
        startTimerHz(30);
    }

    ~TR8SSpectrumMeter() override { stopTimer(); }

    void paint(juce::Graphics& g) override {
        static const char* kLabels[SpectrumAnalyser::kBands] = { "50", "100", "150", "250", "500", "750", "1K", "2K", "4K", "HIGH" };
        static const char* kShort[SpectrumAnalyser::kBands] = { "50", "100", "150", "250", "500", "750", "1K", "2K", "4K", "HI" };

        auto area = getLocalBounds().toFloat();
        auto labelRow = area.removeFromBottom(15.0f);
        area.removeFromBottom(2.0f);

        const int n = SpectrumAnalyser::kBands;
        const float gapX = 4.0f;
        const float colW = (area.getWidth() - gapX * static_cast<float>(n - 1)) / static_cast<float>(n);
        const float gapY = 2.0f;
        const float segH = (area.getHeight() - gapY * static_cast<float>(kSegments - 1)) / static_cast<float>(kSegments);

        for (int b = 0; b < n; ++b) {
            const float x = area.getX() + static_cast<float>(b) * (colW + gapX);
            const float lvl = level[static_cast<size_t>(b)];
            const int lit = juce::jlimit(0, kSegments, static_cast<int>(std::ceil(lvl * static_cast<float>(kSegments) - 0.15f)));
            const int peakSeg = juce::jlimit(0, kSegments, static_cast<int>(std::ceil(peak[static_cast<size_t>(b)] * static_cast<float>(kSegments) - 0.15f)));

            for (int s = 0; s < kSegments; ++s) {
                const float y = area.getBottom() - static_cast<float>(s + 1) * segH - static_cast<float>(s) * gapY;
                juce::Rectangle<float> seg(x, y, colW, segH);
                const float pos = static_cast<float>(s) / static_cast<float>(kSegments - 1);
                const bool on = s < lit;
                const bool isPeak = (s + 1 == peakSeg) && peakSeg > lit;

                juce::Colour col = pos < 0.62f ? juce::Colour(0xff25f08a)
                                 : (pos < 0.84f ? juce::Colour(0xffc8f03c) : juce::Colour(0xffff8a1f));
                if (on) {
                    g.setColour(col.withAlpha(0.20f));
                    g.fillRoundedRectangle(seg.expanded(1.5f, 1.0f), 2.5f);
                    g.setColour(col);
                    g.fillRoundedRectangle(seg, 1.6f);
                } else if (isPeak) {
                    g.setColour(juce::Colours::white.withAlpha(0.85f));
                    g.fillRoundedRectangle(seg, 1.6f);
                } else {
                    g.setColour(juce::Colour(0xff151c24));
                    g.fillRoundedRectangle(seg, 1.6f);
                }
            }

            const bool wide = colW >= 24.0f;
            g.setFont(juce::Font(juce::FontOptions(wide ? 9.5f : 8.5f, juce::Font::bold)));
            g.setColour(juce::Colour(0xff8d99a6));
            g.drawText(wide ? kLabels[b] : kShort[b], juce::Rectangle<float>(x - 3.0f, labelRow.getY(), colW + 6.0f, labelRow.getHeight()),
                       juce::Justification::centred, false);
        }
    }

    // Atualiza ja a partir do sinal real (usado na verificacao por imagem, sem ciclo de eventos)
    void updateOnceForTesting() {
        forceUpdate = true;
        timerCallback();
        forceUpdate = false;
    }

    // Permite desenhar com valores fixos (usado na verificacao por imagem)
    void setLevelsForTesting(const std::array<float, SpectrumAnalyser::kBands>& v) {
        level = v;
        peak = v;
        for (auto& p : peak) p = juce::jmin(1.0f, p + 0.08f);
        testingFrozen = true;
        repaint();
    }

private:
    static constexpr int kSegments = 14;

    void timerCallback() override {
        if (testingFrozen || (!forceUpdate && !isShowing()))
            return;

        std::array<float, SpectrumAnalyser::kBands> db {};
        analyser.computeDb(processor.getSpectrumTap(), db);

        for (size_t b = 0; b < db.size(); ++b) {
            const float v = juce::jlimit(0.0f, 1.0f, (db[b] + 66.0f) / 60.0f);
            if (v > level[b])
                level[b] += (v - level[b]) * 0.7f;
            else
                level[b] = juce::jmax(0.0f, level[b] - 0.06f);

            if (level[b] >= peak[b]) {
                peak[b] = level[b];
                hold[b] = 20;
            } else if (hold[b] > 0) {
                --hold[b];
            } else {
                peak[b] = juce::jmax(level[b], peak[b] - 0.025f);
            }
        }
        repaint();
    }

    ReplicantTR8SAudioProcessor& processor;
    SpectrumAnalyser analyser;
    std::array<float, SpectrumAnalyser::kBands> level {};
    std::array<float, SpectrumAnalyser::kBands> peak {};
    std::array<int, SpectrumAnalyser::kBands> hold {};
    bool testingFrozen = false;
    bool forceUpdate = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TR8SSpectrumMeter)
};

} // namespace ReplicantTR8S
