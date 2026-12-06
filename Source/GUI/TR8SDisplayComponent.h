#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"

namespace ReplicantTR8S {

class TR8SDisplayComponent : public juce::Component {
public:
    explicit TR8SDisplayComponent(ReplicantTR8SAudioProcessor& proc);
    ~TR8SDisplayComponent() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void rebuildCatalogMenus();
    void refreshSelectorsFromEngine();
    void openSampleFileChooserForChannel(int ch);

    // Carrega uma amostra da biblioteca no instrumento selecionado e toca-a
    void loadLibrarySample(const juce::File& file);

    // Navegacao entre kits e padroes (botoes anterior/seguinte e atalhos de teclado)
    void stepKit(int delta);
    void stepPattern(int delta);

    // Atualiza textos e dicas ao mudar o idioma
    void applyLanguage();

    std::function<void()> onStateChanged;
    std::function<void()> onOpenLibrary;

private:
    void openKitBrowser();
    void openPatternBrowser();

    ReplicantTR8SAudioProcessor& processor;

    juce::ComboBox kitCombo;
    juce::ComboBox patternCombo;
    juce::ComboBox toneCombo;

    juce::TextButton prevKitBtn { "<" };
    juce::TextButton nextKitBtn { ">" };
    juce::TextButton findKitBtn { "FIND" };
    juce::TextButton prevPtnBtn { "<" };
    juce::TextButton nextPtnBtn { ">" };
    juce::TextButton findPtnBtn { "FIND" };

    // Quick Kit Bank Buttons (808, 909, 707, 727, 606, CR-78, FM)
    struct QuickKitBtn {
        juce::TextButton button;
        int kitIndex0Based;
    };
    std::array<QuickKitBtn, 7> quickKitButtons;

    juce::TextButton libBtn { "LIBRARY" };
    juce::TextButton loadSampleBtn { "LOAD SMP" };
    juce::TextButton reverseSampleBtn { "REV" };
    juce::TextButton clearSampleBtn { "CLR" };

    std::unique_ptr<juce::FileChooser> fileChooser;
};

} // namespace ReplicantTR8S
