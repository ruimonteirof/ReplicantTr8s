#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "GUI/TR8SLookAndFeel.h"
#include "GUI/TR8SDisplayComponent.h"
#include "GUI/TR8SSpectrumMeter.h"
#include "GUI/TR8SWaveOverview.h"
#include "GUI/TR8SSampleLibrary.h"
#include "GUI/TR8SUiSettings.h"

class ReplicantTR8SAudioProcessorEditor : public juce::AudioProcessorEditor,
                                          public juce::FileDragAndDropTarget,
                                          private juce::Timer {
public:
    explicit ReplicantTR8SAudioProcessorEditor(ReplicantTR8SAudioProcessor&);
    ~ReplicantTR8SAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

    // FileDragAndDropTarget for dropping WAV/AIFF/FLAC/MP3 onto any channel or LCD
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    // Dimensao logica do desenho. A interface e desenhada numa altura fixa de 960 unidades e numa
    // largura logica que se adapta ao formato da janela (1600 a 2100 unidades). Uma transformacao
    // ajusta o conjunto ao tamanho real, centrado, o que permite redimensionar livremente e usar
    // ecra inteiro em ecras 16:9 ou panoramicos sem deformar nem perder nitidez.
    static constexpr int kBaseH = 960;
    static constexpr int kMinLogicalW = 1760;
    static constexpr int kMaxLogicalW = 2100;
    static constexpr int kMinWinW = 800;
    static constexpr int kMinWinH = 480;

    class Content : public juce::Component {
    public:
        explicit Content(ReplicantTR8SAudioProcessorEditor& o) : owner(o) {}
        void paint(juce::Graphics& g) override { owner.paintContent(g); }
        void mouseDown(const juce::MouseEvent& e) override { owner.contentMouseDown(e); }

    private:
        ReplicantTR8SAudioProcessorEditor& owner;
    };

    void paintContent(juce::Graphics& g);
    void contentMouseDown(const juce::MouseEvent& e);
    void layoutContent();
    void applyLanguage();
    void toggleFullscreen();
    void timerCallback() override;
    void handleStepPadClick(int stepIdx, const juce::ModifierKeys& mods);
    void openSampleLibrary();

    ReplicantTR8SAudioProcessor& audioProcessor;
    ReplicantTR8S::TR8SLookAndFeel lookAndFeel;
    juce::ComponentBoundsConstrainer constrainer;
    Content content { *this };
    ReplicantTR8S::TR8SDisplayComponent lcdDisplay;
    ReplicantTR8S::TR8SSpectrumMeter spectrumMeter { audioProcessor };
    ReplicantTR8S::TR8SWaveOverview waveOverview { audioProcessor };
    ReplicantTR8S::SampleLibraryPanel libraryPanel {
        [this](const juce::File& f) { lcdDisplay.loadLibrarySample(f); },
        [this]() { grabKeyboardFocus(); } };
    juce::TooltipWindow tooltipWindow { this, 700 };

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    struct ChannelStripControls {
        juce::Slider tuneKnob;
        juce::Slider decayKnob;
        juce::Slider reverbKnob;
        juce::Slider delayKnob;
        juce::Slider ctrlKnob;
        juce::Slider levelFader;

        std::unique_ptr<SliderAttachment> tuneAtt;
        std::unique_ptr<SliderAttachment> decayAtt;
        std::unique_ptr<SliderAttachment> reverbAtt;
        std::unique_ptr<SliderAttachment> delayAtt;
        std::unique_ptr<SliderAttachment> ctrlAtt;
        std::unique_ptr<SliderAttachment> levelAtt;

        juce::TextButton muteBtn { "M" };
        juce::TextButton soloBtn { "S" };
        juce::TextButton sampleBtn { "SMP" };
        juce::TextButton instPadBtn;
        juce::Rectangle<int> stripBounds;
    };

    std::array<ChannelStripControls, TR8SFirmware::NUM_CHANNELS> channelStrips;

    // Master & Performance Knobs
    juce::Slider tempoKnob;
    juce::Slider shuffleKnob;
    juce::Slider accentKnob;
    juce::Slider scatterDepthKnob;
    juce::Slider reverbKnob;
    juce::Slider delayKnob;
    juce::Slider delayTimeKnob;
    juce::Slider delayFeedbackKnob;
    juce::Slider masterFilterKnob;
    juce::Slider masterDriveKnob;
    juce::Slider masterVolKnob;

    std::unique_ptr<SliderAttachment> tempoAtt;
    std::unique_ptr<SliderAttachment> shuffleAtt;
    std::unique_ptr<SliderAttachment> accentAtt;
    std::unique_ptr<SliderAttachment> scatterDepthAtt;
    std::unique_ptr<SliderAttachment> reverbAtt;
    std::unique_ptr<SliderAttachment> delayAtt;
    std::unique_ptr<SliderAttachment> delayTimeAtt;
    std::unique_ptr<SliderAttachment> delayFeedbackAtt;
    std::unique_ptr<SliderAttachment> masterFilterAtt;
    std::unique_ptr<SliderAttachment> masterDriveAtt;
    std::unique_ptr<SliderAttachment> masterVolAtt;

    // Scatter controls
    juce::TextButton scatterOnBtn { "SCATTER ON" };
    juce::TextButton tempoMinusBtn { "-1" };
    juce::TextButton tempoPlusBtn { "+1" };
    std::array<juce::TextButton, 8> scatterTypeBtns;

    // Transport & Variations
    juce::TextButton startStopBtn { "START / STOP" };
    std::array<juce::TextButton, 8> variationBtns;
    juce::TextButton fillInBtn { "FILL IN" };
    juce::TextButton editAccentBtn { "ACCENT STEP" };
    juce::TextButton clearVarBtn { "CLEAR" };
    juce::TextButton masterFxOnBtn { "ON" };
    bool fxBypassed = false;
    bool applyingBypass = false;
    double savedFilter = 0.5;
    double savedDrive = 0.1;
    bool editingAccentTrack = false;

    // 16 Step Sequencer Rectangles (drawn procedurally for crisp RGB pad lighting)
    std::array<juce::Rectangle<int>, 16> stepPadRects;
    juce::Rectangle<float> ledTempoRect;

    // Runtime Firmware Loader UI (prompts user before starting if firmware is not yet loaded)
    void openFirmwareFileChooser();
    bool tryLoadFirmwareFromFile(const juce::File& file);

    juce::TextButton headerFirmwareBtn { "FW: LOAD..." };
    juce::TextButton donateCoffeeBtn { "DONATE A COFFEE" };
    juce::TextButton langBtn { "PT" };
    juce::TextButton fullBtn { "FULL" };
    juce::String firmwareErrorMsg;
    std::unique_ptr<juce::FileChooser> firmwareChooser;

    // Memoria do tamanho da janela e estado de ecra inteiro
    int logicalW = kMinLogicalW;
    bool enlargedByUs = false;
    juce::Rectangle<int> restoreSize;
    bool sizeDirty = false;
    juce::uint32 lastResizeMs = 0;

    class FirmwareStartupOverlay : public juce::Component {
    public:
        explicit FirmwareStartupOverlay(ReplicantTR8SAudioProcessorEditor& ownerEditor);
        void paint(juce::Graphics& g) override;
        void resized() override;
        void applyLanguage();

    private:
        ReplicantTR8SAudioProcessorEditor& editor;
        juce::TextButton selectFirmwareBtn { "SELECT FIRMWARE FILE (tr8s_sys_v300.zip / TR8S_UP.bin)" };
    };

    FirmwareStartupOverlay firmwareOverlay { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ReplicantTR8SAudioProcessorEditor)
};
