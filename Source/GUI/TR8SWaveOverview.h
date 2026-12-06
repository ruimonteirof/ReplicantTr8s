#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"
#include "../DSP/WaveOverview.h"
#include "TR8SUiSettings.h"
#include <algorithm>
#include <cmath>

namespace ReplicantTR8S {

// Visao geral em forma de onda do compasso (16 passos), com marcadores de passo e de batida.
// Mostra o que o plugin esta a tocar, colocado na posicao exata do compasso; a cabeca de leitura
// percorre o desenho e vai reescrevendo a volta anterior. Le apenas o anel de saida e as fronteiras
// de passo registadas pelo processador (leitura passiva); nao interfere com o audio nem com o motor.
class TR8SWaveOverview : public juce::Component, private juce::Timer {
public:
    explicit TR8SWaveOverview(ReplicantTR8SAudioProcessor& proc) : processor(proc) {
        setInterceptsMouseClicks(false, false);
        startTimerHz(30);
    }

    ~TR8SWaveOverview() override { stopTimer(); }

    void paint(juce::Graphics& g) override {
        constexpr int kCols = WaveOverviewModel::kCols;
        constexpr int kSteps = WaveOverviewModel::kSteps;

        auto area = getLocalBounds().toFloat();
        auto labelRow = area.removeFromBottom(13.0f);
        const auto wave = area;
        const float labelStepW = wave.getWidth() / static_cast<float>(kSteps);

        // Numeracao das batidas (a batida ativa destaca-se)
        const int activeBeat = model.getCurrentStep() >= 0 ? model.getCurrentStep() / 4 : -1;
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        for (int beat = 0; beat < 4; ++beat) {
            const float x = area.getX() + static_cast<float>(beat * 4) * labelStepW;
            g.setColour(beat == activeBeat ? juce::Colour(0xff00e5ff) : juce::Colour(0xff6f7b87));
            g.drawText(juce::String(beat + 1), juce::Rectangle<float>(x + 2.0f, labelRow.getY(), labelStepW * 4.0f - 2.0f, labelRow.getHeight()),
                       juce::Justification::centredLeft, false);
        }

        // Fundo do visor
        g.setColour(juce::Colour(0xff080c11));
        g.fillRoundedRectangle(wave, 4.0f);

        juce::Graphics::ScopedSaveState clipState(g);
        juce::Path clip;
        clip.addRoundedRectangle(wave, 4.0f);
        g.reduceClipRegion(clip);

        const float stepW = wave.getWidth() / static_cast<float>(kSteps);
        const float midY = wave.getCentreY();
        const float halfH = wave.getHeight() * 0.5f - 3.0f;

        // Batidas 2 e 4 ligeiramente mais claras, para ler o compasso de relance
        for (int beat = 1; beat < 4; beat += 2) {
            g.setColour(juce::Colour(0x0cffffff));
            g.fillRect(wave.getX() + static_cast<float>(beat * 4) * stepW, wave.getY(), stepW * 4.0f, wave.getHeight());
        }

        // Linha de zero
        g.setColour(juce::Colour(0x18ffffff));
        g.drawHorizontalLine(static_cast<int>(midY), wave.getX(), wave.getRight());

        // Colunas da forma de onda: pico (esbatido) e valor eficaz (nucleo mais claro)
        const float colW = wave.getWidth() / static_cast<float>(kCols);
        float maxPeak = 0.0f;
        for (int c = 0; c < kCols; ++c) {
            const float pk = model.getPeak(c);
            maxPeak = std::max(maxPeak, pk);
            if (pk <= 0.0005f)
                continue;
            const bool fresh = model.isFresh(c);
            const float x = wave.getX() + static_cast<float>(c) * colW;
            const float hp = toHeight(pk) * halfH;
            const float hr = toHeight(model.getRms(c)) * halfH;

            g.setColour(fresh ? juce::Colour(0xff00c8e6).withAlpha(0.62f) : juce::Colour(0xff25606c).withAlpha(0.80f));
            g.fillRect(x, midY - hp, colW + 0.35f, hp * 2.0f);
            g.setColour(fresh ? juce::Colour(0xffc4f9ff).withAlpha(0.95f) : juce::Colour(0xff3d8b9a).withAlpha(0.90f));
            g.fillRect(x, midY - hr, colW + 0.35f, hr * 2.0f);
        }

        // Marcadores: passo (curto), batida (medio) e inicio do compasso (longo, com mais brilho)
        for (int s = 0; s <= kSteps; ++s) {
            const float x = wave.getX() + static_cast<float>(s) * stepW;
            const bool bar = (s % 16) == 0;
            const bool beat = (s % 4) == 0;
            if (beat) {
                g.setColour(bar ? juce::Colour(0x66ffffff) : juce::Colour(0x38ffffff));
                g.drawVerticalLine(static_cast<int>(x), wave.getY(), wave.getBottom());
            } else {
                g.setColour(juce::Colour(0x1effffff));
                g.drawVerticalLine(static_cast<int>(x), wave.getBottom() - 5.0f, wave.getBottom());
                g.drawVerticalLine(static_cast<int>(x), wave.getY(), wave.getY() + 5.0f);
            }
        }

        // Cabeca de leitura
        const float pp = model.getPlayPosition();
        if (pp >= 0.0f) {
            const float x = wave.getX() + pp * wave.getWidth();
            g.setColour(juce::Colour(0x2200e5ff));
            g.fillRect(x - 3.0f, wave.getY(), 3.0f, wave.getHeight());
            g.setColour(juce::Colours::white.withAlpha(0.92f));
            g.fillRect(x - 0.5f, wave.getY(), 1.5f, wave.getHeight());
        } else if (maxPeak <= 0.0005f) {
            g.setColour(juce::Colour(0xff6f7b87));
            g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::plain)));
            g.drawText(UiSettings::tr("Press START to see the bar", "Prima START para ver o compasso"),
                       wave.toNearestInt(), juce::Justification::centred, false);
        }
    }

    // Atualiza ja a partir do sinal real (usado na verificacao por imagem, sem ciclo de eventos)
    void updateOnceForTesting() {
        forceUpdate = true;
        timerCallback();
        forceUpdate = false;
    }

private:
    static float toHeight(float amp) {
        // Escala quase linear com ligeira compressao: realca as pancadas e ainda deixa ver as caudas
        return juce::jlimit(0.0f, 1.0f, std::pow(std::max(amp, 0.0f), 0.72f));
    }

    void timerCallback() override {
        if (!forceUpdate && !isShowing())
            return;
        const auto& tap = processor.getSpectrumTap();
        const double sr = tap.getSampleRate();
        const double bpm = juce::jlimit(20.0, 400.0, processor.getEngine().getTempoBpm());
        model.update(tap, sr * 60.0 / bpm * 0.25);
        repaint();
    }

    ReplicantTR8SAudioProcessor& processor;
    WaveOverviewModel model;
    bool forceUpdate = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TR8SWaveOverview)
};

} // namespace ReplicantTR8S
