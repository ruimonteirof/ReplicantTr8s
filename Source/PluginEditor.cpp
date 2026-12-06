#include "PluginProcessor.h"
#include "PluginEditor.h"

using ReplicantTR8S::UiSettings::tr;

namespace {
void configureRotaryKnob(juce::Slider& s, juce::Colour accentCol) {
    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    s.setColour(juce::Slider::rotarySliderFillColourId, accentCol);
}

// Medidor de nivel segmentado (verde, ambar, vermelho) desenhado junto a cada fader.
void drawLevelMeter(juce::Graphics& g, juce::Rectangle<float> r, float level) {
    constexpr int kSegments = 14;
    const float segH = (r.getHeight() - static_cast<float>(kSegments - 1)) / static_cast<float>(kSegments);
    const int lit = static_cast<int>(std::ceil(juce::jlimit(0.0f, 1.0f, level) * static_cast<float>(kSegments)));
    for (int i = 0; i < kSegments; ++i) {
        const float y = r.getBottom() - static_cast<float>(i + 1) * segH - static_cast<float>(i);
        juce::Colour on = (i >= kSegments - 2) ? juce::Colour(0xffff3b3b)
                        : (i >= kSegments - 5) ? juce::Colour(0xffffc21a)
                                               : juce::Colour(0xff38ff9c);
        g.setColour(i < lit ? on : juce::Colour(0xff1b222a));
        g.fillRoundedRectangle(r.getX(), y, r.getWidth(), segH, 1.0f);
    }
}
} // namespace

ReplicantTR8SAudioProcessorEditor::ReplicantTR8SAudioProcessorEditor(ReplicantTR8SAudioProcessor& p)
    : AudioProcessorEditor(&p),
      audioProcessor(p),
      lcdDisplay(p)
{
    setLookAndFeel(&lookAndFeel);
    addAndMakeVisible(content);
    setWantsKeyboardFocus(true);

    lcdDisplay.onStateChanged = [this]() {
        repaint();
    };
    content.addAndMakeVisible(lcdDisplay);
    content.addAndMakeVisible(spectrumMeter);
    content.addAndMakeVisible(waveOverview);
    lcdDisplay.onOpenLibrary = [this]() { openSampleLibrary(); };

    auto& apvts = audioProcessor.getAPVTS();
    auto& engine = audioProcessor.getEngine();

    // 1. Setup 11 Channel Strips (BD..RC)
    for (int ch = 0; ch < TR8SFirmware::NUM_CHANNELS; ++ch) {
        auto& strip = channelStrips[static_cast<size_t>(ch)];
        juce::Colour chCol = ReplicantTR8S::TR8SLookAndFeel::getChannelColour(ch);
        juce::String chName = TR8SFirmware::CHANNEL_NAMES[ch];

        configureRotaryKnob(strip.tuneKnob, chCol);
        configureRotaryKnob(strip.decayKnob, chCol);
        configureRotaryKnob(strip.reverbKnob, juce::Colour(0xff1ae5ff).interpolatedWith(chCol, 0.35f));
        configureRotaryKnob(strip.delayKnob, juce::Colour(0xff38ff9c).interpolatedWith(chCol, 0.35f));
        configureRotaryKnob(strip.ctrlKnob, chCol);

        strip.levelFader.setSliderStyle(juce::Slider::LinearVertical);
        strip.levelFader.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        strip.levelFader.setColour(juce::Slider::trackColourId, chCol);

        content.addAndMakeVisible(strip.tuneKnob);
        content.addAndMakeVisible(strip.decayKnob);
        content.addAndMakeVisible(strip.reverbKnob);
        content.addAndMakeVisible(strip.delayKnob);
        content.addAndMakeVisible(strip.ctrlKnob);
        content.addAndMakeVisible(strip.levelFader);

        strip.tuneAtt = std::make_unique<SliderAttachment>(apvts, ReplicantTR8SAudioProcessor::getChannelParamId(ch, "TUNE"), strip.tuneKnob);
        strip.decayAtt = std::make_unique<SliderAttachment>(apvts, ReplicantTR8SAudioProcessor::getChannelParamId(ch, "DECAY"), strip.decayKnob);
        strip.reverbAtt = std::make_unique<SliderAttachment>(apvts, ReplicantTR8SAudioProcessor::getChannelParamId(ch, "REVERB"), strip.reverbKnob);
        strip.delayAtt = std::make_unique<SliderAttachment>(apvts, ReplicantTR8SAudioProcessor::getChannelParamId(ch, "DELAY"), strip.delayKnob);
        strip.ctrlAtt = std::make_unique<SliderAttachment>(apvts, ReplicantTR8SAudioProcessor::getChannelParamId(ch, "CTRL"), strip.ctrlKnob);
        strip.levelAtt = std::make_unique<SliderAttachment>(apvts, ReplicantTR8SAudioProcessor::getChannelParamId(ch, "LEVEL"), strip.levelFader);

        strip.tuneKnob.onValueChange = [this, ch, chName]() {
            float v = static_cast<float>(channelStrips[static_cast<size_t>(ch)].tuneKnob.getValue());
            audioProcessor.getEngine().getVoice(ch).updateSynthWaveformPreview();
            audioProcessor.notifyParameterPopup(chName + " TUNE", juce::String::formatted("%+.1f st", (v - 0.5f) * 24.0f), v);
        };
        strip.decayKnob.onValueChange = [this, ch, chName]() {
            float v = static_cast<float>(channelStrips[static_cast<size_t>(ch)].decayKnob.getValue());
            audioProcessor.getEngine().getVoice(ch).updateSynthWaveformPreview();
            audioProcessor.notifyParameterPopup(chName + " DECAY", juce::String(static_cast<int>(v * 127.0f)), v);
        };
        strip.reverbKnob.onValueChange = [this, ch, chName]() {
            float v = static_cast<float>(channelStrips[static_cast<size_t>(ch)].reverbKnob.getValue());
            audioProcessor.getEngine().setSelectedChannel(ch);
            audioProcessor.notifyParameterPopup(chName + " REVERB", juce::String(static_cast<int>(std::round(v * 100.0f))) + "%", v);
        };
        strip.delayKnob.onValueChange = [this, ch, chName]() {
            float v = static_cast<float>(channelStrips[static_cast<size_t>(ch)].delayKnob.getValue());
            audioProcessor.getEngine().setSelectedChannel(ch);
            audioProcessor.notifyParameterPopup(chName + " DELAY", juce::String(static_cast<int>(std::round(v * 100.0f))) + "%", v);
        };
        strip.ctrlKnob.onValueChange = [this, ch, chName]() {
            float v = static_cast<float>(channelStrips[static_cast<size_t>(ch)].ctrlKnob.getValue());
            audioProcessor.getEngine().getVoice(ch).updateSynthWaveformPreview();
            audioProcessor.notifyParameterPopup(chName + " CTRL", juce::String(static_cast<int>(v * 127.0f)), v);
        };
        strip.levelFader.onValueChange = [this, ch, chName]() {
            float v = static_cast<float>(channelStrips[static_cast<size_t>(ch)].levelFader.getValue());
            int level150 = juce::jlimit(0, ReplicantTR8S::ACBDrumVoice::MAX_MIXER_LEVEL,
                                        static_cast<int>(std::round(v * static_cast<float>(ReplicantTR8S::ACBDrumVoice::MAX_MIXER_LEVEL))));
            audioProcessor.notifyParameterPopup(chName + " LEVEL", juce::String(level150) + " / 150", v);
        };

        // Mute Button
        strip.muteBtn.onClick = [this, ch]() {
            auto& eng = audioProcessor.getEngine();
            eng.setChannelMute(ch, !eng.isChannelMuted(ch));
            repaint();
        };
        content.addAndMakeVisible(strip.muteBtn);

        // Solo Button
        strip.soloBtn.onClick = [this, ch]() {
            auto& eng = audioProcessor.getEngine();
            eng.setChannelSolo(ch, !eng.isChannelSoloed(ch));
            repaint();
        };
        content.addAndMakeVisible(strip.soloBtn);

        // Sample Load Button per channel
        strip.sampleBtn.onClick = [this, ch]() {
            audioProcessor.getEngine().setSelectedChannel(ch);
            lcdDisplay.refreshSelectorsFromEngine();
            lcdDisplay.openSampleFileChooserForChannel(ch);
        };
        content.addAndMakeVisible(strip.sampleBtn);

        // Instrument Select + Audition Pad Button
        strip.instPadBtn.setButtonText(chName);
        strip.instPadBtn.onClick = [this, ch]() {
            auto& eng = audioProcessor.getEngine();
            eng.setSelectedChannel(ch);
            eng.triggerChannel(ch, 0.92f, false);
            lcdDisplay.refreshSelectorsFromEngine();
            repaint();
        };
        content.addAndMakeVisible(strip.instPadBtn);
    }

    // 2. Setup Master & Performance Knobs
    configureRotaryKnob(tempoKnob, juce::Colour(0xff22ff88));
    configureRotaryKnob(shuffleKnob, juce::Colour(0xffff9a1a));
    configureRotaryKnob(accentKnob, juce::Colour(0xffffd21a));
    configureRotaryKnob(scatterDepthKnob, juce::Colour(0xff38ff9c));
    configureRotaryKnob(reverbKnob, juce::Colour(0xff1ae5ff));
    configureRotaryKnob(delayKnob, juce::Colour(0xff1a9cff));
    configureRotaryKnob(delayTimeKnob, juce::Colour(0xff1a9cff));
    configureRotaryKnob(delayFeedbackKnob, juce::Colour(0xff1a9cff));
    configureRotaryKnob(masterFilterKnob, juce::Colour(0xffc93bff));
    configureRotaryKnob(masterDriveKnob, juce::Colour(0xffff3ba8));
    configureRotaryKnob(masterVolKnob, juce::Colour(0xffffffff));

    content.addAndMakeVisible(tempoKnob);
    content.addAndMakeVisible(shuffleKnob);
    content.addAndMakeVisible(accentKnob);
    content.addAndMakeVisible(scatterDepthKnob);
    content.addAndMakeVisible(reverbKnob);
    content.addAndMakeVisible(delayKnob);
    content.addAndMakeVisible(delayTimeKnob);
    content.addAndMakeVisible(delayFeedbackKnob);
    content.addAndMakeVisible(masterFilterKnob);
    content.addAndMakeVisible(masterDriveKnob);
    content.addAndMakeVisible(masterVolKnob);

    tempoKnob.getProperties().set("bigDial", true);
    auto nudgeTempo = [this](double delta) {
        tempoKnob.setValue(juce::jlimit(tempoKnob.getMinimum(), tempoKnob.getMaximum(), tempoKnob.getValue() + delta),
                           juce::sendNotificationSync);
    };
    for (auto* b : { &tempoMinusBtn, &tempoPlusBtn }) {
        b->setColour(juce::TextButton::buttonColourId, juce::Colour(0xff161e27));
        b->setColour(juce::TextButton::textColourOffId, juce::Colour(0xffd9e6f0));
        content.addAndMakeVisible(*b);
    }
    tempoMinusBtn.onClick = [nudgeTempo]() { nudgeTempo(-1.0); };
    tempoPlusBtn.onClick = [nudgeTempo]() { nudgeTempo(+1.0); };

    tempoAtt = std::make_unique<SliderAttachment>(apvts, "TEMPO_BPM", tempoKnob);
    shuffleAtt = std::make_unique<SliderAttachment>(apvts, "SHUFFLE", shuffleKnob);
    accentAtt = std::make_unique<SliderAttachment>(apvts, "ACCENT_LEVEL", accentKnob);
    scatterDepthAtt = std::make_unique<SliderAttachment>(apvts, "SCATTER_DEPTH", scatterDepthKnob);
    reverbAtt = std::make_unique<SliderAttachment>(apvts, "REVERB_LEVEL", reverbKnob);
    delayAtt = std::make_unique<SliderAttachment>(apvts, "DELAY_LEVEL", delayKnob);
    delayTimeAtt = std::make_unique<SliderAttachment>(apvts, "DELAY_TIME", delayTimeKnob);
    delayFeedbackAtt = std::make_unique<SliderAttachment>(apvts, "DELAY_FEEDBACK", delayFeedbackKnob);
    masterFilterAtt = std::make_unique<SliderAttachment>(apvts, "MASTER_FILTER", masterFilterKnob);
    masterDriveAtt = std::make_unique<SliderAttachment>(apvts, "MASTER_DRIVE", masterDriveKnob);
    masterVolAtt = std::make_unique<SliderAttachment>(apvts, "MASTER_VOLUME", masterVolKnob);

    reverbKnob.onValueChange = [this]() {
        float v = static_cast<float>(reverbKnob.getValue());
        audioProcessor.notifyParameterPopup("MASTER REVERB", juce::String(static_cast<int>(v * 100.0f)) + "%", v);
    };
    delayKnob.onValueChange = [this]() {
        float v = static_cast<float>(delayKnob.getValue());
        audioProcessor.notifyParameterPopup("MASTER DELAY", juce::String(static_cast<int>(v * 100.0f)) + "%", v);
    };
    delayTimeKnob.onValueChange = [this]() {
        static const char* kDiv[6] = { "1/16", "1/8T", "1/8", "1/8 DOT", "1/4", "1/4 DOT" };
        const float v = static_cast<float>(delayTimeKnob.getValue());
        audioProcessor.notifyParameterPopup("DELAY TIME", kDiv[juce::jlimit(0, 5, juce::roundToInt(v * 5.0f))], v);
    };
    delayFeedbackKnob.onValueChange = [this]() {
        const float v = static_cast<float>(delayFeedbackKnob.getValue());
        audioProcessor.notifyParameterPopup("DELAY FEEDBACK", juce::String(static_cast<int>(v * 100.0f)) + "%", v);
    };
    masterFilterKnob.onValueChange = [this]() {
        if (!applyingBypass) fxBypassed = false;
        float v = static_cast<float>(masterFilterKnob.getValue());
        juce::String mode = std::abs(v - 0.5f) < 0.03f ? "BYPASS" : (v < 0.5f ? "LPF SWEEP" : "HPF SWEEP");
        audioProcessor.notifyParameterPopup("MASTER FILTER", mode, v);
    };
    masterDriveKnob.onValueChange = [this]() {
        if (!applyingBypass) fxBypassed = false;
        float v = static_cast<float>(masterDriveKnob.getValue());
        audioProcessor.notifyParameterPopup("MASTER DRIVE", juce::String(static_cast<int>(v * 100.0f)) + "%", v);
    };

    // 3. Scatter Buttons
    scatterOnBtn.onClick = [this]() {
        auto& mb = audioProcessor.getEngine().getMasterBus();
        mb.setScatterActive(!mb.isScatterActive());
        repaint();
    };
    scatterOnBtn.setButtonText("SCATTER");
    content.addAndMakeVisible(scatterOnBtn);

    static const char* kScatterNames[8] = { "REV", "GAT", "RP1", "RP2", "HLF", "CHP", "BIT", "PAN" };
    for (int i = 0; i < 8; ++i) {
        scatterTypeBtns[static_cast<size_t>(i)].setButtonText(kScatterNames[i]);
        int stype = i + 1;
        scatterTypeBtns[static_cast<size_t>(i)].onClick = [this, stype]() {
            audioProcessor.getEngine().getMasterBus().setScatterType(stype);
            audioProcessor.notifyParameterPopup("SCATTER TYPE", juce::String(stype) + ": " + kScatterNames[stype - 1], stype / 8.0f);
            repaint();
        };
        content.addAndMakeVisible(scatterTypeBtns[static_cast<size_t>(i)]);
    }

    // 4. Transport & Variation A..H Controls
    startStopBtn.onClick = [this]() {
        auto& eng = audioProcessor.getEngine();
        eng.setPlaying(!eng.isPlaying());
        repaint();
    };
    startStopBtn.setButtonText("START / STOP");
    content.addAndMakeVisible(startStopBtn);

    for (int v = 0; v < 8; ++v) {
        variationBtns[static_cast<size_t>(v)].setButtonText(juce::String::charToString('A' + v));
        variationBtns[static_cast<size_t>(v)].onClick = [this, v]() {
            audioProcessor.getEngine().setCurrentVariation(v);
            repaint();
        };
        content.addAndMakeVisible(variationBtns[static_cast<size_t>(v)]);
    }

    fillInBtn.onClick = [this]() {
        audioProcessor.getEngine().triggerFillIn();
        repaint();
    };
    content.addAndMakeVisible(fillInBtn);

    editAccentBtn.onClick = [this]() {
        editingAccentTrack = !editingAccentTrack;
        repaint();
    };
    editAccentBtn.setButtonText("STEP");
    content.addAndMakeVisible(editAccentBtn);

    clearVarBtn.onClick = [this]() {
        auto& eng = audioProcessor.getEngine();
        eng.clearVariation(eng.getCurrentVariation());
        repaint();
    };
    content.addAndMakeVisible(clearVarBtn);

    headerFirmwareBtn.onClick = [this]() {
        openFirmwareFileChooser();
    };
    content.addAndMakeVisible(headerFirmwareBtn);

    donateCoffeeBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2c2010));
    donateCoffeeBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffffc83b));
    donateCoffeeBtn.onClick = []() {
        juce::URL("https://paypal.me/DanimanX?locale.x=en_US&country.x=CL").launchInDefaultBrowser();
    };
    content.addAndMakeVisible(donateCoffeeBtn);

    masterFxOnBtn.onClick = [this]() {
        applyingBypass = true;
        if (!fxBypassed) {
            savedFilter = masterFilterKnob.getValue();
            savedDrive = masterDriveKnob.getValue();
            masterFilterKnob.setValue(0.5, juce::sendNotificationSync);
            masterDriveKnob.setValue(0.0, juce::sendNotificationSync);
            fxBypassed = true;
        } else {
            masterFilterKnob.setValue(savedFilter, juce::sendNotificationSync);
            masterDriveKnob.setValue(savedDrive, juce::sendNotificationSync);
            fxBypassed = false;
        }
        applyingBypass = false;
    };
    content.addAndMakeVisible(masterFxOnBtn);

    fullBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff14222e));
    fullBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff7ff7ff));
    fullBtn.onClick = [this]() { toggleFullscreen(); };
    content.addAndMakeVisible(fullBtn);

    langBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff14222e));
    langBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff7ff7ff));
    langBtn.onClick = [this]() {
        ReplicantTR8S::UiSettings::setPortuguese(!ReplicantTR8S::UiSettings::isPortuguese());
        applyLanguage();
    };
    content.addAndMakeVisible(langBtn);

    // Add Startup Firmware Modal Overlay on top of all controls when firmware is not yet loaded
    content.addChildComponent(libraryPanel);
    content.addChildComponent(firmwareOverlay);
    firmwareOverlay.setVisible(!engine.isFirmwareLoaded());

    applyLanguage();

    // Janela redimensionavel sem proporcao fixa; o tamanho e memorizado entre sessoes.
    constrainer.setSizeLimits(kMinWinW, kMinWinH, 7680, 4320);
    setConstrainer(&constrainer);
    setResizable(true, true);

    int initW = ReplicantTR8S::UiSettings::get("uiW2", "0").getIntValue();
    int initH = ReplicantTR8S::UiSettings::get("uiH2", "0").getIntValue();
    if (initW < kMinWinW || initH < kMinWinH) {
        // Primeira utilizacao: tamanho padrao ajustado ao ecra principal
        initW = kMinLogicalW;
        initH = kBaseH;
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
            const double fit = juce::jmin(1.0, d->userArea.getWidth() * 0.92 / initW,
                                          (d->userArea.getHeight() - 90) * 0.92 / initH);
            initW = juce::roundToInt(initW * fit);
            initH = juce::roundToInt(initH * fit);
        }
    }
    setSize(juce::jlimit(kMinWinW, 7680, initW), juce::jlimit(kMinWinH, 4320, initH));

    timerCallback();
    startTimerHz(30);
}

ReplicantTR8SAudioProcessorEditor::~ReplicantTR8SAudioProcessorEditor() {
    stopTimer();
    if (sizeDirty && !enlargedByUs) {
        ReplicantTR8S::UiSettings::set("uiW2", juce::String(getWidth()));
        ReplicantTR8S::UiSettings::set("uiH2", juce::String(getHeight()));
    }
    setLookAndFeel(nullptr);
}

void ReplicantTR8SAudioProcessorEditor::applyLanguage() {
    langBtn.setButtonText(ReplicantTR8S::UiSettings::isPortuguese() ? "IDIOMA: PT" : "LANG: EN");
    fullBtn.setTooltip(tr("Full screen on or off (F11). In a plugin host the window is enlarged to the screen size",
                          "Ecr\303\243 inteiro ligado ou desligado (F11). Num anfitri\303\243o de \303\241udio a janela \303\251 ampliada ao tamanho do ecr\303\243"));
    langBtn.setTooltip(tr("Switch interface language (PT / EN)", "Alternar o idioma da interface (PT / EN)"));
    headerFirmwareBtn.setTooltip(tr("Choose a different firmware file", "Escolher outro ficheiro de firmware"));
    donateCoffeeBtn.setTooltip(tr("Opens the original author's donation page", "Abre a p\303\241gina de donativos do autor original"));

    for (int ch = 0; ch < TR8SFirmware::NUM_CHANNELS; ++ch) {
        auto& s = channelStrips[static_cast<size_t>(ch)];
        s.tuneKnob.setTooltip(tr("Tune: pitch of the instrument", "Afina\303\247\303\243o (TUNE) do instrumento"));
        s.decayKnob.setTooltip(tr("Decay: length of the sound", "Dura\303\247\303\243o (DECAY) do som"));
        s.reverbKnob.setTooltip(tr("Reverb send of this instrument", "Envio de reverb deste instrumento"));
        s.delayKnob.setTooltip(tr("Delay send of this instrument", "Envio de delay deste instrumento"));
        s.ctrlKnob.setTooltip(tr("Control: tone parameter of the instrument", "Controlo (CTRL): par\303\242metro de timbre do instrumento"));
        s.levelFader.setTooltip(tr("Level of this instrument (0 to 150)", "N\303\255vel deste instrumento (0 a 150)"));
        s.muteBtn.setTooltip(tr("Mute this instrument", "Silenciar este instrumento (mute)"));
        s.soloBtn.setTooltip(tr("Solo this instrument", "Isolar este instrumento (solo)"));
        s.sampleBtn.setTooltip(tr("Load a sample on this instrument (or drag a file onto the strip)",
                                  "Carregar uma amostra neste instrumento (ou arraste um ficheiro para a coluna)"));
        s.instPadBtn.setTooltip(tr("Select the instrument and play it; the step pads then edit it",
                                   "Selecionar e tocar o instrumento; os passos passam a edit\303\241-lo"));
    }

    tempoKnob.setTooltip(tr("Tempo (BPM)", "Andamento (BPM)"));
    tempoMinusBtn.setTooltip(tr("Tempo down by 1 BPM", "Andamento menos 1 BPM"));
    tempoPlusBtn.setTooltip(tr("Tempo up by 1 BPM", "Andamento mais 1 BPM"));
    shuffleKnob.setTooltip(tr("Shuffle: swing amount", "Shuffle: quantidade de swing"));
    accentKnob.setTooltip(tr("Accent: strength of accented steps", "Acento: intensidade dos passos acentuados"));
    scatterDepthKnob.setTooltip(tr("Scatter depth", "Profundidade do Scatter"));
    masterFilterKnob.setTooltip(tr("Master filter: left low-pass, centre off, right high-pass",
                                   "Filtro geral: esquerda passa-baixo, centro desligado, direita passa-alto"));
    masterDriveKnob.setTooltip(tr("Master drive (saturation)", "Satura\303\247\303\243o geral (drive)"));
    reverbKnob.setTooltip(tr("Master reverb level", "N\303\255vel geral de reverb"));
    delayKnob.setTooltip(tr("Master delay level", "N\303\255vel geral de delay"));
    masterVolKnob.setTooltip(tr("Master volume", "Volume geral"));

    delayTimeKnob.setTooltip(tr("Delay time: note division synced to the tempo", "Tempo do delay: divis\303\243o de nota sincronizada com o andamento"));
    delayFeedbackKnob.setTooltip(tr("Delay feedback: number of repeats", "Realimenta\303\247\303\243o do delay: n\303\272mero de repeti\303\247\303\265es"));
    masterFxOnBtn.setTooltip(tr("Master FX on or off (filter and drive). Off centres the filter and removes the drive; on restores them",
                                "Efeitos gerais ligados ou desligados (filtro e drive). Desligado centra o filtro e anula o drive; ligado rep\303\265e-nos"));
    scatterOnBtn.setTooltip(tr("Scatter pad: turn the automatic bar chopping effect on or off",
                               "Ligar ou desligar o Scatter (efeito autom\303\241tico de corte do compasso)"));
    for (auto& b : scatterTypeBtns)
        b.setTooltip(tr("Scatter type", "Tipo de Scatter"));

    startStopBtn.setTooltip(tr("Start or stop the sequencer (Space bar)", "Iniciar ou parar o sequenciador (barra de espa\303\247o)"));
    for (auto& b : variationBtns)
        b.setTooltip(tr("Pattern variation A to H", "Varia\303\247\303\243o A a H do padr\303\243o"));
    fillInBtn.setTooltip(tr("Play the fill-in pattern", "Tocar o fill-in"));
    editAccentBtn.setTooltip(tr("Accent STEP: edit the accent track instead of the selected instrument",
                                "Acento STEP: editar a pista de acentos em vez do instrumento selecionado"));
    clearVarBtn.setTooltip(tr("Clear the current variation", "Limpar a varia\303\247\303\243o atual"));

    lcdDisplay.applyLanguage();
    libraryPanel.applyLanguage();
    firmwareOverlay.applyLanguage();
    repaint();
}

ReplicantTR8SAudioProcessorEditor::FirmwareStartupOverlay::FirmwareStartupOverlay(ReplicantTR8SAudioProcessorEditor& ownerEditor)
    : editor(ownerEditor)
{
    selectFirmwareBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff00e65b));
    selectFirmwareBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
    selectFirmwareBtn.onClick = [this]() {
        editor.openFirmwareFileChooser();
    };
    addAndMakeVisible(selectFirmwareBtn);
}

void ReplicantTR8SAudioProcessorEditor::FirmwareStartupOverlay::applyLanguage() {
    selectFirmwareBtn.setButtonText(tr("SELECT FIRMWARE FILE (tr8s_sys_v300.zip / TR8S_UP.bin)",
                                       "ESCOLHER O FICHEIRO DE FIRMWARE (tr8s_sys_v300.zip / TR8S_UP.bin)"));
    repaint();
}

void ReplicantTR8SAudioProcessorEditor::FirmwareStartupOverlay::resized() {
    auto b = getLocalBounds();
    selectFirmwareBtn.setBounds(b.getCentreX() - 260, b.getCentreY() + 72, 520, 46);
}

void ReplicantTR8SAudioProcessorEditor::FirmwareStartupOverlay::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xe8080b0f));

    auto box = getLocalBounds().withSizeKeepingCentre(760, 360).toFloat();
    juce::ColourGradient boxGrad(juce::Colour(0xff161d26), box.getX(), box.getY(),
                                 juce::Colour(0xff0e1319), box.getX(), box.getBottom(), false);
    g.setGradientFill(boxGrad);
    g.fillRoundedRectangle(box, 10.0f);

    g.setColour(juce::Colour(0xff00e65b));
    g.drawRoundedRectangle(box, 10.0f, 2.2f);

    int cx = static_cast<int>(box.getX()) + 32;
    int cw = static_cast<int>(box.getWidth()) - 64;
    int cy = static_cast<int>(box.getY()) + 28;

    g.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
    g.setColour(juce::Colour(0xff00e65b));
    g.drawText(tr("FIRMWARE FILE REQUIRED BEFORE STARTING", "\303\211 NECESS\303\201RIO UM FICHEIRO DE FIRMWARE PARA COME\303\207AR"),
               cx, cy, cw, 28, juce::Justification::centred, false);

    g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::plain)));
    g.setColour(juce::Colour(0xffd0dce8));
    g.drawText(tr("For copyright compliance, Replicant TR-8S does not bundle proprietary firmware ROM data.",
                  "Por respeito pelos direitos de autor, este plugin n\303\243o inclui dados propriet\303\241rios do firmware."),
               cx, cy + 38, cw, 22, juce::Justification::centred, false);

    g.setColour(juce::Colour(0xff84f5ff));
    g.setFont(juce::Font(juce::FontOptions(13.5f, juce::Font::bold)));
    g.drawText(tr("1. Obtain the official TR-8S System Program v3.00 archive (tr8s_sys_v300.zip or TR8S_UP.bin).",
                  "1. Obtenha o arquivo oficial do System Program v3.00 (tr8s_sys_v300.zip ou TR8S_UP.bin)."),
               cx, cy + 78, cw, 22, juce::Justification::centred, false);
    g.drawText(tr("2. Click the button below or Drag & Drop the file anywhere onto this window.",
                  "2. Clique no bot\303\243o abaixo ou arraste o ficheiro para qualquer ponto desta janela."),
               cx, cy + 104, cw, 22, juce::Justification::centred, false);
    g.drawText(tr("3. All 128 Factory Kits, 128 Patterns, and 522 Tones will be extracted in memory.",
                  "3. Os 128 kits, 128 padr\303\265es e 522 sons de f\303\241brica s\303\243o lidos para a mem\303\263ria."),
               cx, cy + 130, cw, 22, juce::Justification::centred, false);

    if (editor.firmwareErrorMsg.isNotEmpty()) {
        g.setColour(juce::Colour(0xffff425b));
        g.setFont(juce::Font(juce::FontOptions(13.5f, juce::Font::bold)));
        g.drawText(tr("ERROR: ", "ERRO: ") + editor.firmwareErrorMsg, cx, cy + 166, cw, 22, juce::Justification::centred, false);
    } else {
        g.setColour(juce::Colour(0xff9aaabb));
        g.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::plain)));
        g.drawText(tr("Your firmware path will be remembered automatically for future sessions.",
                      "A localiza\303\247\303\243o do firmware fica memorizada para as sess\303\265es seguintes."),
                   cx, cy + 166, cw, 22, juce::Justification::centred, false);
    }
}

bool ReplicantTR8SAudioProcessorEditor::tryLoadFirmwareFromFile(const juce::File& file) {
    juce::String err;
    if (audioProcessor.getEngine().loadFirmwareFile(file, err)) {
        firmwareErrorMsg.clear();
        lcdDisplay.rebuildCatalogMenus();
        firmwareOverlay.setVisible(false);
        audioProcessor.notifyParameterPopup("FIRMWARE v3.00 LOADED", file.getFileName(), 1.0f);
        repaint();
        return true;
    }
    firmwareErrorMsg = err;
    firmwareOverlay.repaint();
    repaint();
    return false;
}

void ReplicantTR8SAudioProcessorEditor::openFirmwareFileChooser() {
    firmwareChooser = std::make_unique<juce::FileChooser>(
        tr("Select TR-8S Firmware v3.00 (tr8s_sys_v300.zip or TR8S_UP.bin)",
           "Escolher o firmware v3.00 (tr8s_sys_v300.zip ou TR8S_UP.bin)"),
        juce::File::getSpecialLocation(juce::File::userHomeDirectory),
        "*.zip;*.bin");

    auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    firmwareChooser->launchAsync(chooserFlags, [this](const juce::FileChooser& fc) {
        auto result = fc.getResult();
        if (result.existsAsFile()) {
            tryLoadFirmwareFromFile(result);
        }
    });
}

bool ReplicantTR8SAudioProcessorEditor::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        if (juce::File(f).isDirectory())
            return true;
        if (f.endsWithIgnoreCase(".zip") || f.endsWithIgnoreCase(".bin")
            || f.endsWithIgnoreCase(".wav") || f.endsWithIgnoreCase(".aiff") || f.endsWithIgnoreCase(".aif")
            || f.endsWithIgnoreCase(".flac") || f.endsWithIgnoreCase(".mp3") || f.endsWithIgnoreCase(".ogg"))
            return true;
    }
    return false;
}

void ReplicantTR8SAudioProcessorEditor::filesDropped(const juce::StringArray& files, int x, int y) {
    if (files.isEmpty())
        return;

    juce::File f(files[0]);

    // Uma pasta largada na janela passa a ser a biblioteca de amostras
    if (f.isDirectory()) {
        if (audioProcessor.getEngine().isFirmwareLoaded()) {
            openSampleLibrary();
            libraryPanel.setFolder(f, true);
        }
        return;
    }

    if (f.hasFileExtension("zip;bin") || !audioProcessor.getEngine().isFirmwareLoaded()) {
        if (f.hasFileExtension("zip;bin")) {
            tryLoadFirmwareFromFile(f);
            return;
        }
        if (!audioProcessor.getEngine().isFirmwareLoaded()) {
            firmwareErrorMsg = tr("Please drop tr8s_sys_v300.zip or TR8S_UP.bin first.",
                                  "Arraste primeiro o tr8s_sys_v300.zip ou o TR8S_UP.bin.");
            firmwareOverlay.repaint();
            return;
        }
    }

    // As coordenadas recebidas pertencem ao editor; convertem-se para o espaco (escalado) do desenho.
    const auto p = content.getLocalPoint(this, juce::Point<int>(x, y));

    int targetChannel = audioProcessor.getEngine().getSelectedChannel();
    for (int ch = 0; ch < TR8SFirmware::NUM_CHANNELS; ++ch) {
        if (channelStrips[static_cast<size_t>(ch)].stripBounds.contains(p.x, p.y)) {
            targetChannel = ch;
            break;
        }
    }

    if (audioProcessor.getEngine().loadSampleForChannel(targetChannel, f)) {
        audioProcessor.getEngine().setSelectedChannel(targetChannel);
        audioProcessor.getEngine().triggerChannel(targetChannel, 0.95f, false);
        audioProcessor.notifyParameterPopup(
            juce::String(TR8SFirmware::CHANNEL_NAMES[targetChannel]) + tr(" SAMPLE DROPPED", " AMOSTRA CARREGADA"),
            f.getFileName(), 1.0f);
        lcdDisplay.refreshSelectorsFromEngine();
        repaint();
    }
}

bool ReplicantTR8SAudioProcessorEditor::keyPressed(const juce::KeyPress& key) {
    // Atalhos: espaco = iniciar/parar; setas esquerda/direita = padrao; cima/baixo = kit
    if (key == juce::KeyPress::F11Key) { toggleFullscreen(); return true; }
    if (key == juce::KeyPress::escapeKey && libraryPanel.isVisible()) { libraryPanel.close(); return true; }
    if (libraryPanel.isVisible())
        return false; // a biblioteca trata das suas teclas (pesquisa, setas)
    if (key == juce::KeyPress::escapeKey && (enlargedByUs || juce::Desktop::getInstance().getKioskModeComponent() != nullptr)) {
        toggleFullscreen();
        return true;
    }
    if (key == juce::KeyPress::spaceKey) {
        auto& eng = audioProcessor.getEngine();
        eng.setPlaying(!eng.isPlaying());
        repaint();
        return true;
    }
    if (key == juce::KeyPress::leftKey)  { lcdDisplay.stepPattern(-1); return true; }
    if (key == juce::KeyPress::rightKey) { lcdDisplay.stepPattern(+1); return true; }
    if (key == juce::KeyPress::upKey)    { lcdDisplay.stepKit(-1); return true; }
    if (key == juce::KeyPress::downKey)  { lcdDisplay.stepKit(+1); return true; }
    return false;
}

void ReplicantTR8SAudioProcessorEditor::timerCallback() {
    auto& eng = audioProcessor.getEngine();
    bool fwLoaded = eng.isFirmwareLoaded();
    if (firmwareOverlay.isVisible() == fwLoaded) {
        firmwareOverlay.setVisible(!fwLoaded);
        if (fwLoaded)
            lcdDisplay.rebuildCatalogMenus();
    }
    headerFirmwareBtn.setButtonText(fwLoaded ? "FW v3.00: READY (CHANGE)" : "FW: LOAD FILE...");
    headerFirmwareBtn.setColour(juce::TextButton::buttonColourId, fwLoaded ? juce::Colour(0xff142c20) : juce::Colour(0xff521c24));
    headerFirmwareBtn.setColour(juce::TextButton::textColourOffId, fwLoaded ? juce::Colour(0xff38ff9c) : juce::Colour(0xffff8a9a));

    // Update dynamic button colors for MUTE, SOLO, SMP, INST, VARIATION, SCATTER, START/STOP
    for (int ch = 0; ch < TR8SFirmware::NUM_CHANNELS; ++ch) {
        auto& strip = channelStrips[static_cast<size_t>(ch)];
        auto& voice = eng.getVoice(ch);
        voice.decayRecentPeak(0.86f);

        bool muted = eng.isChannelMuted(ch);
        bool soloed = eng.isChannelSoloed(ch);
        bool hasSmp = voice.hasCustomSample();
        bool selected = (eng.getSelectedChannel() == ch);
        juce::Colour chCol = ReplicantTR8S::TR8SLookAndFeel::getChannelColour(ch);

        // Mute ativo a ambar (estado de aviso), solo ativo a ciano
        strip.muteBtn.setColour(juce::TextButton::buttonColourId, muted ? juce::Colour(0xffffa11a) : juce::Colour(0xff18221d));
        strip.muteBtn.setColour(juce::TextButton::textColourOffId, muted ? juce::Colours::black : juce::Colour(0xff8cc4a0));

        strip.soloBtn.setColour(juce::TextButton::buttonColourId, soloed ? juce::Colour(0xff00d4ff) : juce::Colour(0xff162029));
        strip.soloBtn.setColour(juce::TextButton::textColourOffId, soloed ? juce::Colours::black : juce::Colour(0xff8cc0d8));

        strip.sampleBtn.setColour(juce::TextButton::buttonColourId, hasSmp ? juce::Colour(0xffffaa1a) : juce::Colour(0xff1c2128));
        strip.sampleBtn.setColour(juce::TextButton::textColourOffId, hasSmp ? juce::Colours::black : juce::Colour(0xffb4bec9));

        strip.instPadBtn.setColour(juce::TextButton::buttonColourId,
                                   selected ? chCol : juce::Colour(0xff151a20).interpolatedWith(chCol, 0.14f));
        strip.instPadBtn.setColour(juce::TextButton::textColourOffId, selected ? juce::Colours::black : chCol.brighter(0.2f));
    }

    for (int v = 0; v < 8; ++v) {
        bool activeVar = (eng.getCurrentVariation() == v);
        variationBtns[static_cast<size_t>(v)].setColour(
            juce::TextButton::buttonColourId,
            activeVar ? juce::Colour(0xff00e5ff) : juce::Colour(0xff1b222a));
        variationBtns[static_cast<size_t>(v)].setColour(
            juce::TextButton::textColourOffId,
            activeVar ? juce::Colours::black : (v < 4 ? juce::Colour(0xffff9a1a) : juce::Colour(0xff38ff9c)));
    }

    masterFxOnBtn.setColour(juce::TextButton::buttonColourId, fxBypassed ? juce::Colour(0xff1b2228) : juce::Colour(0xff0f3a27));
    masterFxOnBtn.setColour(juce::TextButton::textColourOffId, fxBypassed ? juce::Colour(0xff7b8792) : juce::Colour(0xff38ff9c));

    bool scOn = eng.getMasterBus().isScatterActive();
    scatterOnBtn.setColour(juce::TextButton::buttonColourId, scOn ? juce::Colour(0xffff3b6e) : juce::Colour(0xff1b232d));
    scatterOnBtn.setColour(juce::TextButton::textColourOffId, scOn ? juce::Colours::white : juce::Colour(0xffa9bccc));

    for (int i = 0; i < 8; ++i) {
        bool selType = (eng.getMasterBus().getScatterType() == (i + 1));
        scatterTypeBtns[static_cast<size_t>(i)].setColour(
            juce::TextButton::buttonColourId,
            selType ? juce::Colour(0xff38ff9c) : juce::Colour(0xff182228));
        scatterTypeBtns[static_cast<size_t>(i)].setColour(
            juce::TextButton::textColourOffId,
            selType ? juce::Colours::black : juce::Colour(0xff9ae4c4));
    }

    bool playing = eng.isPlaying();
    startStopBtn.setColour(juce::TextButton::buttonColourId, playing ? juce::Colour(0xff24ff68) : juce::Colour(0xff28322c));
    startStopBtn.setColour(juce::TextButton::textColourOffId, playing ? juce::Colours::black : juce::Colours::white);

    fillInBtn.setColour(juce::TextButton::buttonColourId, eng.isFillInActive() ? juce::Colour(0xffffbe1a) : juce::Colour(0xff282218));
    fillInBtn.setColour(juce::TextButton::textColourOffId, eng.isFillInActive() ? juce::Colours::black : juce::Colour(0xffffdc8c));

    editAccentBtn.setColour(juce::TextButton::buttonColourId, editingAccentTrack ? juce::Colour(0xffff3b5c) : juce::Colour(0xff261b20));
    editAccentBtn.setColour(juce::TextButton::textColourOffId, editingAccentTrack ? juce::Colours::white : juce::Colour(0xffff9cae));

    clearVarBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff241c1c));
    clearVarBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffff9a9a));

    // Memoriza o tamanho da janela depois de o utilizador parar de a redimensionar
    if (sizeDirty && (juce::Time::getMillisecondCounter() - lastResizeMs) > 800u) {
        if (!enlargedByUs) {
            ReplicantTR8S::UiSettings::set("uiW2", juce::String(getWidth()));
            ReplicantTR8S::UiSettings::set("uiH2", juce::String(getHeight()));
        }
        sizeDirty = false;
    }

    lcdDisplay.repaint();
    repaint();
}

void ReplicantTR8SAudioProcessorEditor::openSampleLibrary() {
    const int ch = audioProcessor.getEngine().getSelectedChannel();
    libraryPanel.openFor(juce::String(TR8SFirmware::CHANNEL_NAMES[ch]) + " - " + juce::String(TR8SFirmware::CHANNEL_FULL_NAMES[ch]),
                         ReplicantTR8S::TR8SLookAndFeel::getChannelColour(ch));
}

void ReplicantTR8SAudioProcessorEditor::handleStepPadClick(int stepIdx, const juce::ModifierKeys& mods) {
    auto& eng = audioProcessor.getEngine();
    int targetTrack = editingAccentTrack ? TR8SFirmware::NUM_CHANNELS : eng.getSelectedChannel();
    bool withFlam = mods.isRightButtonDown() || mods.isShiftDown();
    bool weakStep = mods.isAltDown();
    eng.toggleStep(targetTrack, stepIdx, withFlam, weakStep);
    repaint();
}

void ReplicantTR8SAudioProcessorEditor::contentMouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    for (int s = 0; s < 16; ++s) {
        if (stepPadRects[static_cast<size_t>(s)].contains(e.getPosition())) {
            handleStepPadClick(s, e.mods);
            return;
        }
    }
}

namespace {
// Geometria partilhada entre a disposicao dos componentes e o desenho do painel.
struct Geo {
    int W = 1760;
    int x0 = 290;            // inicio da zona dos canais
    int rcW = 350;           // largura da coluna da direita
    int rcX = 0;             // inicio da coluna da direita
    int areaW = 0;           // largura da zona dos 11 canais

    // Faixa superior: posicao (relativa a x0) e largura de cada seccao
    static constexpr int kSecX[5] = { 0, 150, 234, 456, 602 };
    static constexpr int kSecW[5] = { 150, 84, 222, 146, 290 };
    static constexpr int kMeterOffset = 892;

    explicit Geo(int logicalW) : W(logicalW) {
        rcX = W - 20 - rcW;
        areaW = rcX - 15 - x0;
    }
    int stripX(int ch) const { return x0 + (ch * areaW) / 11; }
    int stripW(int ch) const { return stripX(ch + 1) - stripX(ch); }
    int padW() const { return (W - 20 - x0) / 16; }
    int secX(int i) const { return x0 + kSecX[i]; }
    int secW(int i) const { return kSecW[i]; }
    int meterX() const { return x0 + kMeterOffset; }
    int meterW() const { return std::max(0, std::min(380, areaW - kMeterOffset)); }
};

constexpr int kStripTop = 194;
constexpr int kStripBottom = 728;
} // namespace

void ReplicantTR8SAudioProcessorEditor::toggleFullscreen() {
    auto* top = getTopLevelComponent();
    auto& desktop = juce::Desktop::getInstance();

    // Aplicacao autonoma: ecra inteiro verdadeiro (modo quiosque)
    if (dynamic_cast<juce::ResizableWindow*>(top) != nullptr) {
        desktop.setKioskModeComponent(desktop.getKioskModeComponent() == top ? nullptr : top, false);
        return;
    }

    // Plugin dentro de um anfitri\303\243o: a janela e do anfitri\303\243o, por isso ampliamos o editor
    // ate ao tamanho util do ecra e o anfitri\303\243o acompanha (a maioria o faz).
    if (!enlargedByUs) {
        restoreSize = juce::Rectangle<int>(0, 0, getWidth(), getHeight());
        const auto* d = desktop.getDisplays().getDisplayForRect(getScreenBounds());
        if (d == nullptr)
            d = desktop.getDisplays().getPrimaryDisplay();
        if (d != nullptr) {
            enlargedByUs = true;
            setSize(d->userArea.getWidth() - 24, d->userArea.getHeight() - 110);
        }
    } else {
        enlargedByUs = false;
        setSize(restoreSize.getWidth(), restoreSize.getHeight());
    }
}

void ReplicantTR8SAudioProcessorEditor::resized() {
    const int w = juce::jmax(1, getWidth());
    const int h = juce::jmax(1, getHeight());

    // Escala que faz caber o desenho; a largura logica absorve a diferenca de formato do ecra
    const double scale = juce::jmin(static_cast<double>(w) / kMinLogicalW, static_cast<double>(h) / kBaseH);
    logicalW = juce::jlimit(kMinLogicalW, kMaxLogicalW, juce::roundToInt(w / scale));

    const double offX = (w - logicalW * scale) * 0.5;
    const double offY = (h - kBaseH * scale) * 0.5;
    content.setTransform(juce::AffineTransform::scale(static_cast<float>(scale))
                             .translated(static_cast<float>(offX), static_cast<float>(offY)));
    content.setBounds(0, 0, logicalW, kBaseH);
    layoutContent();

    sizeDirty = true;
    lastResizeMs = juce::Time::getMillisecondCounter();
}

void ReplicantTR8SAudioProcessorEditor::layoutContent() {
    const Geo geo(logicalW);
    const int x0 = geo.x0;

    // Barra superior
    headerFirmwareBtn.setBounds(300, 10, 176, 22);
    donateCoffeeBtn.setBounds(482, 10, 134, 22);
    langBtn.setBounds(geo.W - 20 - 100, 10, 100, 22);
    fullBtn.setBounds(geo.W - 20 - 100 - 6 - 110, 10, 110, 22);

    // Coluna da esquerda: volume e drive, limpar e fill-in, variacoes A a H
    masterVolKnob.setBounds(53, 76, 64, 64);
    masterDriveKnob.setBounds(173, 76, 64, 64);
    clearVarBtn.setBounds(30, 158, 104, 36);
    fillInBtn.setBounds(146, 158, 104, 36);
    for (int v = 0; v < 8; ++v) {
        const int col = v % 4;
        const int row = v / 4;
        variationBtns[static_cast<size_t>(v)].setBounds(28 + col * 60, 566 + row * 56, 52, 48);
    }

    // Faixa superior: ACCENT, REVERB, DELAY (nivel, tempo, realimentacao), MASTER FX, SCATTER e medidor
    accentKnob.setBounds(geo.secX(0) + 12, 80, 56, 56);
    editAccentBtn.setBounds(geo.secX(0) + 82, 92, 60, 32);
    reverbKnob.setBounds(geo.secX(1) + 14, 80, 56, 56);
    delayKnob.setBounds(geo.secX(2) + 9, 80, 56, 56);
    delayTimeKnob.setBounds(geo.secX(2) + 74 + 9, 80, 56, 56);
    delayFeedbackKnob.setBounds(geo.secX(2) + 148 + 9, 80, 56, 56);
    masterFxOnBtn.setBounds(geo.secX(3) + 10, 92, 52, 32);
    masterFilterKnob.setBounds(geo.secX(3) + 72, 80, 56, 56);

    const int scX = geo.secX(4);
    const int scW = geo.secW(4);
    scatterDepthKnob.setBounds(scX + 7, 80, 56, 56);
    const int cellW = juce::jmin(54, (scW - 74 - 10) / 4 - 4);
    for (int i = 0; i < 8; ++i)
        scatterTypeBtns[static_cast<size_t>(i)].setBounds(scX + 74 + (i % 4) * (cellW + 4), 84 + (i / 4) * 36, cellW, 30);

    spectrumMeter.setVisible(geo.meterW() >= 120);
    spectrumMeter.setBounds(geo.meterX() + 14, 76, std::max(10, geo.meterW() - 28), 108);

    // Canais
    for (int ch = 0; ch < TR8SFirmware::NUM_CHANNELS; ++ch) {
        const int sx = geo.stripX(ch);
        const int sw = geo.stripW(ch);
        const int cx = sx + sw / 2;
        auto& strip = channelStrips[static_cast<size_t>(ch)];
        strip.stripBounds = juce::Rectangle<int>(sx, kStripTop, sw, kStripBottom - kStripTop);

        strip.tuneKnob.setBounds(cx - 26, 220, 52, 52);
        strip.decayKnob.setBounds(cx - 26, 292, 52, 52);
        strip.ctrlKnob.setBounds(cx - 26, 364, 52, 52);

        strip.reverbKnob.setBounds(cx - 40, 436, 36, 36);
        strip.delayKnob.setBounds(cx + 4, 436, 36, 36);

        strip.levelFader.setBounds(cx - 24, 500, 36, 140);

        strip.muteBtn.setBounds(cx - 38, 646, 22, 20);
        strip.soloBtn.setBounds(cx - 14, 646, 22, 20);
        strip.sampleBtn.setBounds(cx + 10, 646, 30, 20);

        strip.instPadBtn.setBounds(sx + 8, 688, sw - 16, 34);
    }

    // Coluna da direita: visor, cartao de tempo e shuffle, pad de scatter
    lcdDisplay.setBounds(geo.rcX, 42, geo.rcW, 444);

    tempoKnob.setBounds(geo.rcX + 16, 522, 112, 112);
    shuffleKnob.setBounds(geo.rcX + 186, 526, 64, 64);
    tempoMinusBtn.setBounds(geo.rcX + 168, 600, 76, 28);
    tempoPlusBtn.setBounds(geo.rcX + 252, 600, 76, 28);
    scatterOnBtn.setBounds(geo.rcX, 650, geo.rcW, 56);

    // Rodape: start/stop e passos
    startStopBtn.setBounds(52, 800, 166, 84);
    waveOverview.setBounds(28, 706, 234, 70);
    const int padW = geo.padW();
    for (int s = 0; s < 16; ++s)
        stepPadRects[static_cast<size_t>(s)] = juce::Rectangle<int>(x0 + s * padW, 792, padW - 8, 96);

    libraryPanel.setBounds(content.getLocalBounds());
    firmwareOverlay.setBounds(content.getLocalBounds());
}

void ReplicantTR8SAudioProcessorEditor::paint(juce::Graphics& g) {
    // Fundo da janela (visivel apenas nas margens quando o formato nao coincide com o desenho)
    g.fillAll(juce::Colour(0xff0d0f12));
}

void ReplicantTR8SAudioProcessorEditor::paintContent(juce::Graphics& g) {
    const Geo geo(logicalW);
    const int W = geo.W;
    const int x0 = geo.x0;
    const auto& eng = audioProcessor.getEngine();

    const juce::Colour labelCol(0xffd3dae2);
    const juce::Colour lineCol(0xff8a929c);

    // 1. Chassis preto brilhante com aresta
    juce::ColourGradient bgGrad(juce::Colour(0xff1b1d21), 0.0f, 0.0f,
                                juce::Colour(0xff0c0d0f), 0.0f, static_cast<float>(kBaseH), false);
    g.setGradientFill(bgGrad);
    g.fillAll();
    g.setColour(juce::Colour(0xff2f343b));
    g.drawRoundedRectangle(3.0f, 3.0f, static_cast<float>(W) - 6.0f, static_cast<float>(kBaseH) - 6.0f, 10.0f, 2.0f);

    // 2. Barra superior: titulo e subtitulo
    {
        const juce::Font titleFont(juce::FontOptions(24.0f, juce::Font::bold));
        g.setFont(titleFont);
        g.setColour(juce::Colours::white);
        juce::GlyphArrangement ga;
        ga.addLineOfText(titleFont, "RmF", 0.0f, 0.0f);
        const int wRmf = static_cast<int>(std::ceil(ga.getBoundingBox(0, -1, true).getWidth())) + 2;
        g.drawText("RmF", 20, 7, wRmf, 28, juce::Justification::centredLeft, false);
        g.setFont(juce::Font(juce::FontOptions(17.0f, juce::Font::bold)));
        g.setColour(juce::Colour(0xff00e65b));
        g.drawText("- V1.1", 20 + wRmf + 4, 7, 120, 28, juce::Justification::centredLeft, false);
    }
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.setColour(juce::Colour(0xff00e65b));
    g.drawText("RHYTHM PERFORMER  |  ACB + FM + SAMPLES", 630, 10, W - 630 - 250, 22, juce::Justification::centredLeft, true);
    g.setColour(juce::Colour(0xff00e65b));
    g.fillRect(20, 37, W - 40, 2);

    // Cartoes e etiquetas da faixa superior
    auto drawCard = [&](juce::Rectangle<float> r, float radius, juce::uint32 fill) {
        g.setColour(juce::Colour(fill));
        g.fillRoundedRectangle(r, radius);
        g.setColour(juce::Colour(0x1affffff));
        g.drawRoundedRectangle(r, radius, 1.0f);
        g.setColour(juce::Colour(0x10ffffff));
        g.drawHorizontalLine(static_cast<int>(r.getY()) + 1, r.getX() + radius, r.getRight() - radius);
    };

    g.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::bold)));
    g.setColour(labelCol);
    g.drawText("VOLUME", 33, 52, 104, 18, juce::Justification::centred, false);
    g.drawText("DRIVE", 153, 52, 104, 18, juce::Justification::centred, false);

    const char* kSecTitles[5] = { "ACCENT", "REVERB", "DELAY", "MASTER FX", "SCATTER" };
    for (int i = 0; i < 5; ++i) {
        const int sx = geo.secX(i);
        const int sw = geo.secW(i);
        drawCard(juce::Rectangle<float>(static_cast<float>(sx + 2), 46.0f, static_cast<float>(sw - 4), 146.0f), 10.0f, 0xff12171d);
        juce::Font tf(juce::FontOptions(12.5f, juce::Font::bold));
        tf.setExtraKerningFactor(0.08f);
        g.setFont(tf);
        g.setColour(labelCol);
        g.drawText(kSecTitles[i], sx, 50, sw, 20, juce::Justification::centred, false);
    }
    // Cartao do medidor de espetro
    if (geo.meterW() >= 120) {
        drawCard(juce::Rectangle<float>(static_cast<float>(geo.meterX() + 2), 46.0f, static_cast<float>(geo.meterW() - 4), 146.0f), 10.0f, 0xff12171d);
        juce::Font tf(juce::FontOptions(12.5f, juce::Font::bold));
        tf.setExtraKerningFactor(0.08f);
        g.setFont(tf);
        g.setColour(labelCol);
        g.drawText(tr("SPECTRUM", "ESPETRO"), geo.meterX(), 50, geo.meterW(), 20, juce::Justification::centred, false);
    }

    {
        const int ax = geo.secX(0) + 12;
        const int rx = geo.secX(1) + 14;
        const int d0 = geo.secX(2) + 9;
        const int fx = geo.secX(3) + 72;
        const int sx = geo.secX(4) + 7;
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.setColour(juce::Colour(0xffa9b3be));
        g.drawText("LEVEL", ax, 138, 56, 14, juce::Justification::centred, false);
        g.drawText("LEVEL", rx, 138, 56, 14, juce::Justification::centred, false);
        g.drawText("LEVEL", d0, 138, 56, 14, juce::Justification::centred, false);
        g.drawText("TIME", d0 + 74, 138, 56, 14, juce::Justification::centred, false);
        g.drawText("FEEDBACK", d0 + 148 - 6, 138, 68, 14, juce::Justification::centred, false);
        g.drawText("LPF / HPF", fx - 8, 138, 72, 14, juce::Justification::centred, false);
        g.drawText("DEPTH", sx, 138, 56, 14, juce::Justification::centred, false);

        // Leituras digitais por baixo dos potenciometros
        auto pct = [](const juce::Slider& sl) { return juce::String(juce::roundToInt(static_cast<float>(sl.getValue()) * 100.0f)) + "%"; };
        static const char* kDiv[6] = { "1/16", "1/8T", "1/8", "1/8.", "1/4", "1/4." };
        const double f = masterFilterKnob.getValue();
        const juce::String fText = std::abs(f - 0.5) < 0.03 ? juce::String("BYPASS")
            : (f < 0.5 ? "LPF " + juce::String(juce::roundToInt(static_cast<float>(0.5 - f) * 200.0f)) + "%"
                       : "HPF " + juce::String(juce::roundToInt(static_cast<float>(f - 0.5) * 200.0f)) + "%");
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.setColour(juce::Colour(0xff7fe7ff));
        g.drawText(pct(accentKnob), ax, 158, 56, 16, juce::Justification::centred, false);
        g.drawText(pct(reverbKnob), rx, 158, 56, 16, juce::Justification::centred, false);
        g.drawText(pct(delayKnob), d0, 158, 56, 16, juce::Justification::centred, false);
        g.drawText(kDiv[juce::jlimit(0, 5, juce::roundToInt(static_cast<float>(delayTimeKnob.getValue()) * 5.0f))],
                   d0 + 74, 158, 56, 16, juce::Justification::centred, false);
        g.drawText(pct(delayFeedbackKnob), d0 + 148, 158, 56, 16, juce::Justification::centred, false);
        g.drawText(fText, fx - 8, 158, 72, 16, juce::Justification::centred, false);
        g.drawText(pct(scatterDepthKnob), sx, 158, 56, 16, juce::Justification::centred, false);
    }

    // 4. Painel de informacao (coluna da esquerda)
    {
        juce::Rectangle<float> info(20.0f, 214.0f, 250.0f, 176.0f);
        drawCard(info, 10.0f, 0xff12161b);

        const int sel = eng.getSelectedChannel();
        const juce::Colour selCol = ReplicantTR8S::TR8SLookAndFeel::getChannelColour(sel);

        g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
        g.setColour(juce::Colour(0xff8f99a4));
        g.drawText(editingAccentTrack ? tr("TR-REC TARGET", "TR-REC ALVO") : tr("TR-REC TARGET", "TR-REC ALVO"),
                   34, 222, 220, 16, juce::Justification::centredLeft, false);

        g.setFont(juce::Font(juce::FontOptions(40.0f, juce::Font::bold)));
        g.setColour(editingAccentTrack ? juce::Colour(0xffff3b5c) : selCol);
        g.drawText(editingAccentTrack ? "ACC" : juce::String(TR8SFirmware::CHANNEL_NAMES[sel]),
                   34, 238, 220, 48, juce::Justification::centredLeft, false);

        g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
        g.setColour(juce::Colours::white);
        g.drawText(editingAccentTrack ? tr("ACCENT TRACK", "PISTA DE ACENTOS")
                                      : juce::String(TR8SFirmware::CHANNEL_FULL_NAMES[sel]).toUpperCase(),
                   34, 288, 220, 18, juce::Justification::centredLeft, true);

        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::plain)));
        g.setColour(juce::Colour(0xffa9b3be));
        g.drawText(tr("Variation ", "Varia\303\247\303\243o ") + juce::String::charToString(static_cast<juce::juce_wchar>('A' + eng.getCurrentVariation())),
                   34, 312, 220, 16, juce::Justification::centredLeft, false);
        g.drawText(tr("Step ", "Passo ") + juce::String(eng.getCurrentStep() + 1) + " / 16"
                   + (eng.isPlaying() ? tr("   RUNNING", "   EM REPRODU\303\207\303\203O") : tr("   STOPPED", "   PARADO")),
                   34, 330, 220, 16, juce::Justification::centredLeft, true);
        g.drawText(eng.isFirmwareLoaded() ? tr("Firmware v3.00 loaded", "Firmware v3.00 carregado")
                                          : tr("Firmware not loaded", "Firmware n\303\243o carregado"),
                   34, 348, 220, 16, juce::Justification::centredLeft, true);
        g.drawText(tr("Tempo ", "Andamento ") + juce::String(eng.getTempoBpm(), 1) + " BPM",
                   34, 366, 220, 16, juce::Justification::centredLeft, false);
    }

    // Painel de ajuda
    {
        juce::Rectangle<float> help(20.0f, 404.0f, 250.0f, 132.0f);
        drawCard(help, 10.0f, 0xff12161b);
        g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
        g.setColour(juce::Colour(0xff00e5ff));
        g.drawText(tr("TIPS", "DICAS"), 34, 410, 220, 16, juce::Justification::centredLeft, false);
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::plain)));
        g.setColour(juce::Colour(0xffb9c4cf));
        g.drawFittedText(tr("Drop a WAV/AIFF/FLAC/MP3 on a channel or on the LCD.\n"
                            "Steps: click = on/off, right-click or Shift = flam, Alt = weak.\n"
                            "Keys: Space = start/stop, arrows = pattern and kit, F11 = full screen.\n"
                            "LIBRARY (LCD): pick the folder with your samples (house drum one-shots) and browse them.",
                            "Largue um WAV/AIFF/FLAC/MP3 num canal ou no LCD.\n"
                            "Passos: clique = ligar/desligar, bot\303\243o direito ou Shift = flam, Alt = fraco.\n"
                            "Teclas: espa\303\247o = iniciar/parar, setas = padr\303\243o e kit, F11 = ecr\303\243 inteiro.\n"
                            "BIBLIOT. (LCD): escolha a pasta com as suas amostras (bateria de house) e percorra-as."),
                         juce::Rectangle<int>(32, 428, 226, 104), juce::Justification::topLeft, 8, 1.0f);
    }

    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.setColour(labelCol);
    g.drawText(tr("VARIATION", "VARIA\303\207\303\203O"), 28, 544, 232, 18, juce::Justification::centred, false);

    // Visao geral do compasso (forma de onda com marcadores de passo e batida)
    {
        juce::Rectangle<float> ov(20.0f, 682.0f, 250.0f, 104.0f);
        drawCard(ov, 10.0f, 0xff12161b);
        g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
        g.setColour(juce::Colour(0xff00e5ff));
        g.drawText(tr("BAR OVERVIEW", "VIS\303\203O GERAL DO COMPASSO"), 34, 686, 220, 16, juce::Justification::centredLeft, false);
    }

    // 5. Faixa dos canais: etiquetas, separadores de grupo e desenho de cada coluna
    {
        const int bounds[6] = { 0, 2, 5, 7, 9, 11 };
        for (int gi = 0; gi < 5; ++gi) {
            const int xa = geo.stripX(bounds[gi]);
            const int xb = geo.stripX(bounds[gi + 1]);
            drawCard(juce::Rectangle<float>(static_cast<float>(xa + 2), static_cast<float>(kStripTop - 2),
                                            static_cast<float>(xb - xa - 4), static_cast<float>(kStripBottom - kStripTop + 6)),
                     8.0f, 0xff121519);
        }
        // Linha que liga os potenciometros CTRL, como no painel
        g.setColour(lineCol.withAlpha(0.55f));
        for (int ch = 0; ch < TR8SFirmware::NUM_CHANNELS - 1; ++ch) {
            const int c0 = geo.stripX(ch) + geo.stripW(ch) / 2 + 27;
            const int c1 = geo.stripX(ch + 1) + geo.stripW(ch + 1) / 2 - 27;
            g.drawHorizontalLine(390, static_cast<float>(c0), static_cast<float>(c1));
        }
    }

    for (int ch = 0; ch < TR8SFirmware::NUM_CHANNELS; ++ch) {
        const int sx = geo.stripX(ch);
        const int sw = geo.stripW(ch);
        const int cx = sx + sw / 2;
        const bool isSel = (eng.getSelectedChannel() == ch);
        const bool muted = eng.isChannelMuted(ch);
        const juce::Colour chCol = ReplicantTR8S::TR8SLookAndFeel::getChannelColour(ch);
        const auto& voice = eng.getVoice(ch);

        if (isSel) {
            g.setColour(chCol.withAlpha(0.07f));
            g.fillRoundedRectangle(static_cast<float>(sx + 2), static_cast<float>(kStripTop), static_cast<float>(sw - 4),
                                   static_cast<float>(kStripBottom - kStripTop), 5.0f);
            g.setColour(chCol.withAlpha(0.9f));
            g.drawRoundedRectangle(static_cast<float>(sx + 2), static_cast<float>(kStripTop), static_cast<float>(sw - 4),
                                   static_cast<float>(kStripBottom - kStripTop), 5.0f, 1.6f);
        }

        // Capsula com o nome do instrumento, com marca de atividade na cor do canal
        juce::Rectangle<float> cap(static_cast<float>(sx + 6), 198.0f, static_cast<float>(sw - 12), 17.0f);
        g.setColour(muted ? juce::Colour(0xff6a717a) : juce::Colour(0xffd9dee4));
        g.fillRoundedRectangle(cap, 3.0f);
        const float peak = voice.getRecentPeak();
        g.setColour(peak > 0.05f ? chCol.brighter(0.4f) : chCol.withAlpha(0.8f));
        g.fillRoundedRectangle(cap.getX(), cap.getY(), 5.0f, cap.getHeight(), 2.0f);
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        g.setColour(muted ? juce::Colour(0xffe9edf1) : juce::Colour(0xff15181c));
        g.drawFittedText(muted ? tr("MUTE", "MUDO") : juce::String(TR8SFirmware::CHANNEL_FULL_NAMES[ch]).toUpperCase(),
                         cap.withTrimmedLeft(7.0f).toNearestInt(), juce::Justification::centred, 1, 0.75f);

        // Legendas dos potenciometros
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.setColour(juce::Colour(0xffd0d7df));
        g.drawText("TUNE", sx, 272, sw, 14, juce::Justification::centred, false);
        g.drawText("DECAY", sx, 344, sw, 14, juce::Justification::centred, false);
        g.drawText("CTRL", sx, 416, sw, 14, juce::Justification::centred, false);

        g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
        g.setColour(juce::Colour(0xff8ff0ff));
        g.drawText("REV", cx - 42, 472, 40, 12, juce::Justification::centred, false);
        g.setColour(juce::Colour(0xff7affc4));
        g.drawText("DLY", cx + 2, 472, 40, 12, juce::Justification::centred, false);

        // Valor numerico do nivel e medidor de pico junto ao fader
        const int chLevel150 = juce::jlimit(0, ReplicantTR8S::ACBDrumVoice::MAX_MIXER_LEVEL,
                                            static_cast<int>(std::round(voice.getLevel() * static_cast<float>(ReplicantTR8S::ACBDrumVoice::MAX_MIXER_LEVEL))));
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.setColour(juce::Colour(0xffe6ebf0));
        g.drawText(juce::String(chLevel150), cx - 24, 486, 36, 13, juce::Justification::centred, false);
        drawLevelMeter(g, juce::Rectangle<float>(static_cast<float>(cx + 16), 510.0f, 7.0f, 120.0f), muted ? 0.0f : peak);

        // Tone ou amostra por cima do botao do instrumento
        const juce::String shortTone = voice.hasCustomSample()
            ? ("[U] " + voice.getCustomSampleName())
            : juce::String(TR8SFirmware::FACTORY_TONES[voice.getToneId()].name);
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::plain)));
        g.setColour(voice.hasCustomSample() ? juce::Colour(0xffffc842) : juce::Colour(0xff9ce2f6));
        g.drawText(shortTone, sx + 4, 668, sw - 8, 14, juce::Justification::centred, true);
    }

    // 6. Coluna da direita: cartao de tempo e shuffle, legenda do pad de scatter
    {
        drawCard(juce::Rectangle<float>(static_cast<float>(geo.rcX), 498.0f, static_cast<float>(geo.rcW), 144.0f), 14.0f, 0xff12171d);

        juce::Font tf(juce::FontOptions(12.5f, juce::Font::bold));
        tf.setExtraKerningFactor(0.08f);
        g.setFont(tf);
        g.setColour(labelCol);
        g.drawText("TEMPO", geo.rcX + 18, 504, 110, 16, juce::Justification::centredLeft, false);
        g.drawText("SHUFFLE", geo.rcX + 168, 504, 100, 16, juce::Justification::centredLeft, false);

        // Estado de reproducao ao lado do titulo do tempo
        const bool running = eng.isPlaying();
        g.setColour(running ? juce::Colour(0xff22ff88) : juce::Colour(0xff4a5560));
        g.fillEllipse(static_cast<float>(geo.rcX + 70), 508.0f, 8.0f, 8.0f);

        g.setFont(juce::Font(juce::FontOptions(18.0f, juce::Font::bold)));
        g.setColour(juce::Colour(0xffffb347));
        g.drawText(juce::String(juce::roundToInt(static_cast<float>(shuffleKnob.getValue()) * 100.0f)) + "%",
                   geo.rcX + 268, 534, 64, 26, juce::Justification::centredLeft, false);
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.setColour(juce::Colour(0xff8d99a6));
        g.drawText(tr("SWING", "SWING"), geo.rcX + 268, 558, 64, 14, juce::Justification::centredLeft, false);

        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.setColour(juce::Colour(0xff8d99a6));
        g.drawText(tr("SCATTER PAD: press to turn the chopping effect on or off", "PAD DE SCATTER: ligar ou desligar o efeito de corte"),
                   geo.rcX, 710, geo.rcW, 14, juce::Justification::centred, false);
    }

    // 7. Banner de alvo do sequenciador
    {
        const int selCh = eng.getSelectedChannel();
        g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
        g.setColour(juce::Colour(0xff8ffaff));
        const juce::String seqHeader = editingAccentTrack
            ? tr("TR-REC TARGET: [ACCENT TRACK]  |  16-STEP SEQUENCER", "TR-REC ALVO: [PISTA DE ACENTOS]  |  SEQUENCIADOR DE 16 PASSOS")
            : (tr("TR-REC TARGET: [", "TR-REC ALVO: [") + juce::String(TR8SFirmware::CHANNEL_NAMES[selCh]) + " - "
                + juce::String(TR8SFirmware::CHANNEL_FULL_NAMES[selCh]) + "]  |  VAR ["
                + juce::String::charToString(static_cast<juce::juce_wchar>('A' + eng.getCurrentVariation())) + "]");
        g.drawText(seqHeader, x0, 734, geo.areaW, 24, juce::Justification::centredLeft, true);
    }

    // 8. Passos: regua de reproducao, numeros, pads e chavetas de tempo do compasso
    const int curVar = eng.getCurrentVariation();
    const int curPlayStep = eng.getCurrentStep();
    const bool isRunning = eng.isPlaying();
    const int selCh = eng.getSelectedChannel();
    const int targetTrack = editingAccentTrack ? TR8SFirmware::NUM_CHANNELS : selCh;

    static const juce::Colour kGroupColours[4] = {
        juce::Colour(0xffff2b38), // passos 1 a 4: vermelho
        juce::Colour(0xffff7e1a), // passos 5 a 8: laranja
        juce::Colour(0xffd6ee3a), // passos 9 a 12: amarelo esverdeado
        juce::Colour(0xffc4d6ff)  // passos 13 a 16: azul claro
    };

    for (int s = 0; s < 16; ++s) {
        const auto pr = stepPadRects[static_cast<size_t>(s)].toFloat();
        const bool here = isRunning && (curPlayStep == s);
        juce::Rectangle<float> marker(pr.getX() + 8.0f, 764.0f, pr.getWidth() - 16.0f, 5.0f);
        if (here) {
            g.setColour(juce::Colour(0xff38ff9c).withAlpha(0.35f));
            g.fillRoundedRectangle(marker.expanded(0.0f, 2.0f), 3.0f);
        }
        g.setColour(here ? juce::Colour(0xff38ff9c) : juce::Colour(0xff1d242c));
        g.fillRoundedRectangle(marker, 2.5f);

        g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
        g.setColour(here ? juce::Colour(0xff38ff9c) : labelCol);
        g.drawText(juce::String(s + 1), static_cast<int>(pr.getX()), 770, static_cast<int>(pr.getWidth()), 20,
                   juce::Justification::centred, false);
    }

    for (int s = 0; s < 16; ++s) {
        auto r = stepPadRects[static_cast<size_t>(s)].toFloat();
        const juce::Colour grpCol = kGroupColours[s / 4];
        const auto cell = eng.getStep(curVar, targetTrack, s);
        const bool stepActive = (cell.velocity > 0);
        const bool isPlayhead = isRunning && (curPlayStep == s);
        const bool hasFlam = (cell.flags & 0x0F) != 0;

        if (isPlayhead) {
            g.setColour(juce::Colours::white.withAlpha(0.30f));
            g.fillRoundedRectangle(r.expanded(3.0f, 3.0f), 8.0f);
        }

        g.setColour(juce::Colour(0xff0b0e12));
        g.fillRoundedRectangle(r, 6.0f);

        juce::Colour padFill = stepActive
            ? grpCol.withAlpha(cell.velocity > 90 ? 0.95f : (cell.velocity < 65 ? 0.50f : 0.80f))
            : grpCol.withAlpha(0.13f);
        if (isPlayhead)
            padFill = padFill.interpolatedWith(juce::Colours::white, 0.55f);

        auto innerPad = r.reduced(3.0f, 3.0f);
        // Brilho do pad aceso: gradiente do centro para as margens
        if (stepActive) {
            g.setColour(grpCol.withAlpha(0.22f));
            g.fillRoundedRectangle(r.expanded(1.5f), 7.0f);
        }
        juce::ColourGradient pg(padFill.brighter(0.18f), innerPad.getCentreX(), innerPad.getY(),
                                padFill.darker(0.22f), innerPad.getCentreX(), innerPad.getBottom(), false);
        g.setGradientFill(pg);
        g.fillRoundedRectangle(innerPad, 5.0f);

        const juce::Rectangle<float> ledBar(innerPad.getX() + 12.0f, innerPad.getY() + 7.0f, innerPad.getWidth() - 24.0f, 7.0f);
        g.setColour(isPlayhead ? juce::Colour(0xff38ff9c) : (stepActive ? juce::Colours::white : juce::Colour(0xff262c34)));
        g.fillRoundedRectangle(ledBar, 2.5f);

        if (stepActive) {
            const juce::String tag = hasFlam ? "FLAM" : (cell.velocity > 95 ? "ACC" : (cell.velocity < 65 ? "WEAK" : "ON"));
            g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
            g.setColour(juce::Colours::black.withAlpha(0.88f));
            g.drawText(tag, innerPad.reduced(2.0f, 6.0f), juce::Justification::centredBottom, false);
        }

        g.setColour(isPlayhead ? juce::Colours::white : grpCol.withAlpha(stepActive ? 1.0f : 0.35f));
        g.drawRoundedRectangle(innerPad, 5.0f, isPlayhead ? 2.2f : 1.2f);
    }

    // Chavetas de tempo do compasso por baixo dos pads (grupos de quatro passos)
    for (int grp = 0; grp < 4; ++grp) {
        const auto a = stepPadRects[static_cast<size_t>(grp * 4)];
        const auto b = stepPadRects[static_cast<size_t>(grp * 4 + 3)];
        g.setColour(kGroupColours[grp].withAlpha(0.85f));
        g.drawHorizontalLine(900, static_cast<float>(a.getX() + 6), static_cast<float>(b.getRight() - 6));
        g.drawVerticalLine(a.getX() + 6, 895.0f, 900.0f);
        g.drawVerticalLine(b.getRight() - 6, 895.0f, 900.0f);
        g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
        g.setColour(labelCol);
        g.drawText(tr("BEAT ", "TEMPO ") + juce::String(grp + 1), a.getX(), 904, b.getRight() - a.getX(), 16,
                   juce::Justification::centred, false);
    }

    // Etiqueta do botao de arranque
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.setColour(juce::Colour(0xffa9b3be));
    g.drawText(tr("SPACE BAR", "BARRA DE ESPA\303\207O"), 52, 888, 166, 14, juce::Justification::centred, false);
}
