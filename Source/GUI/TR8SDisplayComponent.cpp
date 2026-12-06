#include "TR8SDisplayComponent.h"
#include "TR8SLookAndFeel.h"
#include "TR8SUiSettings.h"

namespace ReplicantTR8S {

using UiSettings::tr;

namespace {

// ----------------------------------------------------------------------------
// Janela de pesquisa de kits e padroes: filtro por texto, so favoritos e marcacao
// de favoritos. Seleciona e carrega logo ao escolher uma linha (clique ou setas).
// ----------------------------------------------------------------------------
class CatalogBrowser : public juce::Component,
                       private juce::ListBoxModel,
                       private juce::TextEditor::Listener {
public:
    CatalogBrowser(juce::StringArray namesIn, int currentIndex, juce::String catalogKeyIn,
                   std::function<void(int)> pickCallback)
        : names(std::move(namesIn)),
          catalogKey(std::move(catalogKeyIn)),
          onPick(std::move(pickCallback)),
          currentIdx(currentIndex)
    {
        favourites = UiSettings::loadFavourites(catalogKey);

        searchBox.setTextToShowWhenEmpty(tr("Search by name or number...", "Pesquisar por nome ou n\303\272mero..."),
                                         juce::Colour(0xff7b8a99));
        searchBox.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff0b1218));
        searchBox.setColour(juce::TextEditor::textColourId, juce::Colour(0xffd0f4ff));
        searchBox.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff24485c));
        searchBox.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xff38ff9c));
        searchBox.setFont(juce::Font(juce::FontOptions(15.0f)));
        searchBox.addListener(this);
        addAndMakeVisible(searchBox);

        favOnlyBtn.setButtonText(tr("Favourites only", "S\303\263 favoritos"));
        favOnlyBtn.setClickingTogglesState(true);
        favOnlyBtn.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffd0f4ff));
        favOnlyBtn.setColour(juce::ToggleButton::tickColourId, juce::Colour(0xff38ff9c));
        favOnlyBtn.onClick = [this] { applyFilter(); };
        addAndMakeVisible(favOnlyBtn);

        favToggleBtn.setButtonText(tr("Add / remove favourite", "Adicionar / remover favorito"));
        favToggleBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff14222e));
        favToggleBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffffc83b));
        favToggleBtn.onClick = [this] { toggleFavouriteOfSelection(); };
        addAndMakeVisible(favToggleBtn);

        list.setModel(this);
        list.setRowHeight(24);
        list.setColour(juce::ListBox::backgroundColourId, juce::Colour(0xff0b1218));
        list.setColour(juce::ListBox::outlineColourId, juce::Colour(0xff24485c));
        list.setOutlineThickness(1);
        addAndMakeVisible(list);

        applyFilter();
        setSize(420, 480);
    }

    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff101820)); }

    void resized() override {
        auto b = getLocalBounds().reduced(10);
        searchBox.setBounds(b.removeFromTop(30));
        b.removeFromTop(6);
        auto row = b.removeFromTop(28);
        favOnlyBtn.setBounds(row.removeFromLeft(row.getWidth() / 2 - 3));
        row.removeFromLeft(6);
        favToggleBtn.setBounds(row);
        b.removeFromTop(6);
        list.setBounds(b);
    }

    void parentHierarchyChanged() override {
        juce::Component::SafePointer<juce::TextEditor> safe(&searchBox);
        juce::MessageManager::callAsync([safe] {
            if (safe != nullptr)
                safe->grabKeyboardFocus();
        });
    }

private:
    // ListBoxModel
    int getNumRows() override { return visible.size(); }

    void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) override {
        if (!juce::isPositiveAndBelow(row, visible.size()))
            return;
        const int idx = visible[row];
        if (selected)
            g.fillAll(juce::Colour(0xff1f5a73));
        else if (row % 2 == 1)
            g.fillAll(juce::Colour(0x0cffffff));

        if (favourites.contains(idx)) {
            juce::Path star;
            star.addStar({ 11.0f, static_cast<float>(h) * 0.5f }, 5, 3.6f, 7.4f);
            g.setColour(juce::Colour(0xffffc83b));
            g.fillPath(star);
        }

        g.setColour(selected ? juce::Colours::white : juce::Colour(0xffd0f4ff));
        g.setFont(juce::Font(juce::FontOptions(14.0f)));
        g.drawText(names[idx], 26, 0, w - 30, h, juce::Justification::centredLeft, true);
    }

    void selectedRowsChanged(int lastRowSelected) override {
        if (suppressPick || !juce::isPositiveAndBelow(lastRowSelected, visible.size()))
            return;
        currentIdx = visible[lastRowSelected];
        onPick(currentIdx);
    }

    void returnKeyPressed(int) override {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();
    }

    // TextEditor::Listener
    void textEditorTextChanged(juce::TextEditor&) override { applyFilter(); }

    void textEditorReturnKeyPressed(juce::TextEditor&) override {
        if (visible.size() > 0 && list.getSelectedRow() < 0)
            list.selectRow(0);
        list.grabKeyboardFocus();
    }

    void applyFilter() {
        const juce::String query = searchBox.getText().trim();
        visible.clear();
        for (int i = 0; i < names.size(); ++i) {
            if (favOnlyBtn.getToggleState() && !favourites.contains(i))
                continue;
            if (query.isNotEmpty() && !names[i].containsIgnoreCase(query))
                continue;
            visible.add(i);
        }

        suppressPick = true;
        list.deselectAllRows();
        list.updateContent();
        const int row = visible.indexOf(currentIdx);
        if (row >= 0) {
            list.selectRow(row);
            list.scrollToEnsureRowIsOnscreen(row);
        }
        suppressPick = false;
        list.repaint();
    }

    void toggleFavouriteOfSelection() {
        const int row = list.getSelectedRow();
        if (!juce::isPositiveAndBelow(row, visible.size()))
            return;
        const int idx = visible[row];
        if (favourites.contains(idx))
            favourites.removeFirstMatchingValue(idx);
        else
            favourites.add(idx);
        UiSettings::saveFavourites(catalogKey, favourites);
        if (favOnlyBtn.getToggleState())
            applyFilter();
        else
            list.repaint();
    }

    juce::StringArray names;
    juce::String catalogKey;
    std::function<void(int)> onPick;
    int currentIdx = 0;
    bool suppressPick = false;

    juce::Array<int> favourites;
    juce::Array<int> visible;

    juce::TextEditor searchBox;
    juce::ToggleButton favOnlyBtn;
    juce::TextButton favToggleBtn;
    juce::ListBox list { "catalog", nullptr };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CatalogBrowser)
};

juce::String kitLabel(int i) {
    const auto& k = TR8SFirmware::FACTORY_KITS[i];
    return juce::String::formatted("KIT %03d: ", k.number) + juce::String(k.name);
}

juce::String patternLabel(int i) {
    const auto& p = TR8SFirmware::FACTORY_PATTERNS[i];
    return "PTN " + juce::String(p.code) + ": " + juce::String(p.name);
}

} // namespace

TR8SDisplayComponent::TR8SDisplayComponent(ReplicantTR8SAudioProcessor& proc)
    : processor(proc)
{
    auto& engine = processor.getEngine();

    kitCombo.onChange = [this]() {
        int id = kitCombo.getSelectedId();
        if (id >= 1 && id <= TR8SFirmware::NUM_KITS) {
            processor.getEngine().loadFactoryKit(id - 1);
            refreshSelectorsFromEngine();
            if (onStateChanged) onStateChanged();
        }
    };
    addAndMakeVisible(kitCombo);

    patternCombo.onChange = [this]() {
        int id = patternCombo.getSelectedId();
        if (id >= 1 && id <= TR8SFirmware::NUM_PATTERNS) {
            processor.getEngine().loadFactoryPattern(id - 1, false);
            refreshSelectorsFromEngine();
            if (onStateChanged) onStateChanged();
        }
    };
    addAndMakeVisible(patternCombo);

    toneCombo.onChange = [this]() {
        int id = toneCombo.getSelectedId();
        if (id >= 1 && id <= TR8SFirmware::NUM_TONES) {
            int ch = processor.getEngine().getSelectedChannel();
            auto& v = processor.getEngine().getVoice(ch);
            v.clearCustomSample();
            v.setToneId(static_cast<uint16_t>(id - 1));
            v.updateSynthWaveformPreview();
            processor.getEngine().triggerChannel(ch, 0.9f, false);
            if (onStateChanged) onStateChanged();
        }
    };
    addAndMakeVisible(toneCombo);

    // Navegacao: anterior, seguinte e pesquisa para kits e padroes
    for (auto* btn : { &prevKitBtn, &nextKitBtn, &findKitBtn, &prevPtnBtn, &nextPtnBtn, &findPtnBtn }) {
        btn->setColour(juce::TextButton::buttonColourId, juce::Colour(0xff14222e));
        btn->setColour(juce::TextButton::textColourOffId, juce::Colour(0xff7ff7ff));
        addAndMakeVisible(*btn);
    }
    prevKitBtn.onClick = [this]() { stepKit(-1); };
    nextKitBtn.onClick = [this]() { stepKit(+1); };
    findKitBtn.onClick = [this]() { openKitBrowser(); };
    prevPtnBtn.onClick = [this]() { stepPattern(-1); };
    nextPtnBtn.onClick = [this]() { stepPattern(+1); };
    findPtnBtn.onClick = [this]() { openPatternBrowser(); };

    // Quick Kit Bank Buttons: 808 (Kit 1), 909 (Kit 2), 707 (Kit 3), 727 (Kit 4), 606 (Kit 5), CR-78 (Kit 85), FM (Kit 87)
    static const char* kQuickLabels[7] = { "808", "909", "707", "727", "606", "CR-78", "FM" };
    static const int   kQuickKits[7]   = { 0,     1,     2,     3,     4,     84,      86   };

    for (int i = 0; i < 7; ++i) {
        quickKitButtons[static_cast<size_t>(i)].button.setButtonText(kQuickLabels[i]);
        quickKitButtons[static_cast<size_t>(i)].kitIndex0Based = kQuickKits[i];
        int targetKit = kQuickKits[i];
        quickKitButtons[static_cast<size_t>(i)].button.onClick = [this, targetKit]() {
            processor.getEngine().loadFactoryKit(targetKit);
            refreshSelectorsFromEngine();
            if (onStateChanged) onStateChanged();
        };
        quickKitButtons[static_cast<size_t>(i)].button.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff14222e));
        quickKitButtons[static_cast<size_t>(i)].button.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff7ff7ff));
        addAndMakeVisible(quickKitButtons[static_cast<size_t>(i)].button);
    }

    // Sample Loader Controls
    loadSampleBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff123c4a));
    loadSampleBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff42ffd4));
    loadSampleBtn.onClick = [this]() {
        openSampleFileChooserForChannel(processor.getEngine().getSelectedChannel());
    };
    addAndMakeVisible(loadSampleBtn);

    reverseSampleBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff1a2634));
    reverseSampleBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff9ce6ff));
    reverseSampleBtn.onClick = [this]() {
        int ch = processor.getEngine().getSelectedChannel();
        auto& v = processor.getEngine().getVoice(ch);
        v.setSampleReverse(!v.isSampleReversed());
        processor.getEngine().triggerChannel(ch, 0.9f, false);
        repaint();
    };
    addAndMakeVisible(reverseSampleBtn);

    clearSampleBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2e1820));
    clearSampleBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffff8a9a));
    clearSampleBtn.onClick = [this]() {
        int ch = processor.getEngine().getSelectedChannel();
        processor.getEngine().getVoice(ch).clearCustomSample();
        refreshSelectorsFromEngine();
        repaint();
    };
    addAndMakeVisible(clearSampleBtn);

    applyLanguage();
    rebuildCatalogMenus();
    juce::ignoreUnused(engine);
}

void TR8SDisplayComponent::applyLanguage() {
    findKitBtn.setButtonText(tr("FIND", "PESQ."));
    findPtnBtn.setButtonText(tr("FIND", "PESQ."));

    kitCombo.setTooltip(tr("Factory kit (sound set of the 11 instruments)",
                           "Kit de f\303\241brica (conjunto de sons dos 11 instrumentos)"));
    patternCombo.setTooltip(tr("Factory pattern (sequence of the 11 instruments)",
                               "Padr\303\243o de f\303\241brica (sequ\303\252ncia dos 11 instrumentos)"));
    toneCombo.setTooltip(tr("Tone of the selected instrument", "Som (tone) do instrumento selecionado"));

    prevKitBtn.setTooltip(tr("Previous kit", "Kit anterior"));
    nextKitBtn.setTooltip(tr("Next kit", "Kit seguinte"));
    findKitBtn.setTooltip(tr("Search kits by name or number, with favourites",
                             "Pesquisar kits por nome ou n\303\272mero, com favoritos"));
    prevPtnBtn.setTooltip(tr("Previous pattern", "Padr\303\243o anterior"));
    nextPtnBtn.setTooltip(tr("Next pattern", "Padr\303\243o seguinte"));
    findPtnBtn.setTooltip(tr("Search patterns by name or number, with favourites",
                             "Pesquisar padr\303\265es por nome ou n\303\272mero, com favoritos"));

    for (auto& q : quickKitButtons)
        q.button.setTooltip(tr("Load this kit", "Carregar este kit"));

    loadSampleBtn.setTooltip(tr("Load an audio sample onto the selected instrument",
                                "Carregar uma amostra de \303\241udio no instrumento selecionado"));
    reverseSampleBtn.setTooltip(tr("Reverse the user sample", "Inverter a amostra do utilizador"));
    clearSampleBtn.setTooltip(tr("Remove the user sample", "Remover a amostra do utilizador"));
    repaint();
}

void TR8SDisplayComponent::rebuildCatalogMenus() {
    kitCombo.clear(juce::dontSendNotification);
    for (int i = 0; i < TR8SFirmware::NUM_KITS; ++i)
        kitCombo.addItem(kitLabel(i), i + 1);

    patternCombo.clear(juce::dontSendNotification);
    for (int i = 0; i < TR8SFirmware::NUM_PATTERNS; ++i)
        patternCombo.addItem(patternLabel(i), i + 1);

    toneCombo.clear(juce::dontSendNotification);
    for (int i = 0; i < TR8SFirmware::NUM_TONES; ++i) {
        const auto& t = TR8SFirmware::FACTORY_TONES[i];
        const char* engTag = (t.engineType == 1) ? "ACB" : (t.engineType == 3 ? "FM" : "PCM");
        toneCombo.addItem(juce::String::formatted("[%03d ", t.id) + juce::String(engTag) + "] " + juce::String(t.name), i + 1);
    }

    refreshSelectorsFromEngine();
}

void TR8SDisplayComponent::refreshSelectorsFromEngine() {
    const auto& engine = processor.getEngine();
    kitCombo.setSelectedId(engine.getCurrentKitIndex() + 1, juce::dontSendNotification);
    patternCombo.setSelectedId(engine.getCurrentPatternIndex() + 1, juce::dontSendNotification);
    int ch = engine.getSelectedChannel();
    toneCombo.setSelectedId(static_cast<int>(engine.getVoice(ch).getToneId()) + 1, juce::dontSendNotification);
    repaint();
}

void TR8SDisplayComponent::stepKit(int delta) {
    auto& eng = processor.getEngine();
    const int n = TR8SFirmware::NUM_KITS;
    const int next = ((eng.getCurrentKitIndex() + delta) % n + n) % n;
    eng.loadFactoryKit(next);
    refreshSelectorsFromEngine();
    if (onStateChanged) onStateChanged();
}

void TR8SDisplayComponent::stepPattern(int delta) {
    auto& eng = processor.getEngine();
    const int n = TR8SFirmware::NUM_PATTERNS;
    const int next = ((eng.getCurrentPatternIndex() + delta) % n + n) % n;
    eng.loadFactoryPattern(next, false);
    refreshSelectorsFromEngine();
    if (onStateChanged) onStateChanged();
}

void TR8SDisplayComponent::openKitBrowser() {
    juce::StringArray names;
    for (int i = 0; i < TR8SFirmware::NUM_KITS; ++i)
        names.add(kitLabel(i));

    juce::Component::SafePointer<TR8SDisplayComponent> safe(this);
    auto browser = std::make_unique<CatalogBrowser>(
        names, processor.getEngine().getCurrentKitIndex(), "kits",
        [safe](int idx) {
            if (safe == nullptr) return;
            safe->processor.getEngine().loadFactoryKit(idx);
            safe->refreshSelectorsFromEngine();
            if (safe->onStateChanged) safe->onStateChanged();
        });
    juce::CallOutBox::launchAsynchronously(std::move(browser), findKitBtn.getScreenBounds(), nullptr);
}

void TR8SDisplayComponent::openPatternBrowser() {
    juce::StringArray names;
    for (int i = 0; i < TR8SFirmware::NUM_PATTERNS; ++i)
        names.add(patternLabel(i));

    juce::Component::SafePointer<TR8SDisplayComponent> safe(this);
    auto browser = std::make_unique<CatalogBrowser>(
        names, processor.getEngine().getCurrentPatternIndex(), "patterns",
        [safe](int idx) {
            if (safe == nullptr) return;
            safe->processor.getEngine().loadFactoryPattern(idx, false);
            safe->refreshSelectorsFromEngine();
            if (safe->onStateChanged) safe->onStateChanged();
        });
    juce::CallOutBox::launchAsynchronously(std::move(browser), findPtnBtn.getScreenBounds(), nullptr);
}

void TR8SDisplayComponent::openSampleFileChooserForChannel(int ch) {
    processor.getEngine().setSelectedChannel(ch);
    fileChooser = std::make_unique<juce::FileChooser>(
        tr("Load Audio Sample for Channel ", "Carregar amostra de \303\241udio para o canal ") + juce::String(TR8SFirmware::CHANNEL_NAMES[ch]),
        juce::File::getSpecialLocation(juce::File::userHomeDirectory),
        "*.wav;*.aiff;*.aif;*.flac;*.mp3;*.ogg");

    auto browserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser->launchAsync(browserFlags, [this, ch](const juce::FileChooser& fc) {
        auto result = fc.getResult();
        if (result.existsAsFile()) {
            if (processor.getEngine().loadSampleForChannel(ch, result)) {
                processor.getEngine().triggerChannel(ch, 0.95f, false);
                processor.notifyParameterPopup(
                    juce::String(TR8SFirmware::CHANNEL_NAMES[ch]) + tr(" SAMPLE LOADED", " AMOSTRA CARREGADA"),
                    result.getFileName(), 1.0f);
                refreshSelectorsFromEngine();
                if (onStateChanged) onStateChanged();
            }
        }
    });
}

void TR8SDisplayComponent::resized() {
    auto b = getLocalBounds().reduced(8, 6);
    int bottomCtrlH = 46;
    auto ctrlArea = b.removeFromBottom(bottomCtrlH);

    // Linha 1: [<] KIT [>] [PESQ] + botoes rapidos (808, 909, 707, 727, 606, CR-78, FM)
    auto row1 = ctrlArea.removeFromTop(21);
    prevKitBtn.setBounds(row1.removeFromLeft(22));
    row1.removeFromLeft(2);
    kitCombo.setBounds(row1.removeFromLeft(128));
    row1.removeFromLeft(2);
    nextKitBtn.setBounds(row1.removeFromLeft(22));
    row1.removeFromLeft(2);
    findKitBtn.setBounds(row1.removeFromLeft(44));
    row1.removeFromLeft(4);
    int qBtnW = (row1.getWidth()) / 7;
    for (int i = 0; i < 7; ++i) {
        quickKitButtons[static_cast<size_t>(i)].button.setBounds(row1.removeFromLeft(qBtnW).reduced(1, 0));
    }

    ctrlArea.removeFromTop(4);
    // Linha 2: [<] PTN [>] [PESQ] + TONE + botoes de amostra
    auto row2 = ctrlArea;
    prevPtnBtn.setBounds(row2.removeFromLeft(22));
    row2.removeFromLeft(2);
    patternCombo.setBounds(row2.removeFromLeft(128));
    row2.removeFromLeft(2);
    nextPtnBtn.setBounds(row2.removeFromLeft(22));
    row2.removeFromLeft(2);
    findPtnBtn.setBounds(row2.removeFromLeft(44));
    row2.removeFromLeft(4);
    clearSampleBtn.setBounds(row2.removeFromRight(36));
    row2.removeFromRight(2);
    reverseSampleBtn.setBounds(row2.removeFromRight(36));
    row2.removeFromRight(2);
    loadSampleBtn.setBounds(row2.removeFromRight(68));
    row2.removeFromRight(4);
    toneCombo.setBounds(row2);
}

void TR8SDisplayComponent::paint(juce::Graphics& g) {
    auto fullBounds = getLocalBounds().toFloat();

    // 1. Recessed glossy black bezel around LCD
    g.setColour(juce::Colour(0xff06090c));
    g.fillRoundedRectangle(fullBounds, 6.0f);
    g.setColour(juce::Colour(0xff2c3844));
    g.drawRoundedRectangle(fullBounds.reduced(0.5f), 6.0f, 1.5f);

    // Inner backlit LCD screen area (above the combo/button controls)
    auto screenRect = fullBounds.reduced(8.0f, 6.0f);
    screenRect.removeFromBottom(50.0f);

    juce::ColourGradient lcdGrad(juce::Colour(0xff071821), screenRect.getX(), screenRect.getY(),
                                 juce::Colour(0xff040f16), screenRect.getX(), screenRect.getBottom(), false);
    g.setGradientFill(lcdGrad);
    g.fillRoundedRectangle(screenRect, 4.0f);

    // Subtle LCD scanline grid
    g.setColour(juce::Colour(0xff0d2a38).withAlpha(0.35f));
    for (float sy = screenRect.getY() + 2.0f; sy < screenRect.getBottom(); sy += 3.0f) {
        g.drawHorizontalLine(static_cast<int>(sy), screenRect.getX() + 2.0f, screenRect.getRight() - 2.0f);
    }

    g.setColour(juce::Colour(0xff1be0ff).withAlpha(0.45f));
    g.drawRoundedRectangle(screenRect, 4.0f, 1.2f);

    const auto& engine = processor.getEngine();
    int selCh = engine.getSelectedChannel();
    const auto& voice = engine.getVoice(selCh);
    const auto& tone = TR8SFirmware::FACTORY_TONES[voice.getToneId()];
    juce::Colour chCol = TR8SLookAndFeel::getChannelColour(selCh);

    // 2. Top Status Ribbon inside LCD
    auto topBar = screenRect.reduced(6.0f, 4.0f).removeFromTop(18.0f);
    g.setColour(juce::Colour(0xff103647));
    g.fillRoundedRectangle(topBar, 2.5f);

    g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
    g.setColour(juce::Colour(0xff84f5ff));
    juce::String statusLeft = "PTN " + engine.getCurrentPatternCode() + "  " + engine.getCurrentPatternName()
        + "  |  KIT " + juce::String::formatted("%03d", engine.getCurrentKitIndex() + 1)
        + "  " + engine.getCurrentKitName();
    g.drawText(statusLeft, topBar.reduced(6.0f, 0.0f), juce::Justification::centredLeft, true);

    juce::String statusRight = juce::String::formatted("VAR [%c]  STEP %02d/16",
        'A' + engine.getCurrentVariation(),
        engine.getCurrentStep() + 1);
    g.setColour(juce::Colour(0xff38ff9c));
    g.drawText(statusRight, topBar.reduced(6.0f, 0.0f), juce::Justification::centredRight, false);

    // 3. Split Main LCD into Left Info/Params Pane & Right Waveform/Scope Pane
    auto bodyArea = screenRect.reduced(8.0f, 4.0f);
    bodyArea.removeFromTop(21.0f);
    auto leftPane = bodyArea.removeFromLeft(bodyArea.getWidth() * 0.48f);
    bodyArea.removeFromLeft(6.0f);
    auto rightPane = bodyArea;

    // Left Pane: Selected Channel & Tone / Sample Name
    g.setColour(chCol);
    g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
    g.drawText(juce::String::formatted("CH %02d [", selCh + 1)
               + juce::String(TR8SFirmware::CHANNEL_NAMES[selCh]) + "] - "
               + juce::String(TR8SFirmware::CHANNEL_FULL_NAMES[selCh]),
               leftPane.removeFromTop(17.0f), juce::Justification::centredLeft, false);

    // Engine / Sample Tag + Tone Name
    juce::String srcBadge;
    juce::String instName;
    if (voice.hasCustomSample()) {
        srcBadge = voice.isSampleReversed() ? tr("USER SMP [REV]", "AMOSTRA [REV]") : tr("USER SAMPLE", "AMOSTRA");
        instName = voice.getCustomSampleName();
    } else {
        srcBadge = (tone.engineType == 1) ? "ACB CIRCUIT" : (tone.engineType == 3 ? "FM 2-OP" : "PCM SYNTH");
        instName = juce::String::formatted("%03d: ", tone.id) + juce::String(tone.name);
    }

    auto toneRow = leftPane.removeFromTop(18.0f);
    g.setColour(voice.hasCustomSample() ? juce::Colour(0xffffb82b) : juce::Colour(0xff42ffd4));
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.drawText(srcBadge + "  >>  " + instName, toneRow, juce::Justification::centredLeft, true);

    leftPane.removeFromTop(3.0f);

    // Parameter Bar Graphs (TUNE, DECAY, REV, DLY, CTRL, LEVEL 0..150)
    struct ParamBar { const char* name; float val; juce::String text; };
    float semi = (voice.getTune() - 0.5f) * 24.0f;
    float revVal = engine.getChannelReverbSend(selCh);
    float dlyVal = engine.getChannelDelaySend(selCh);
    int lvl150 = juce::jlimit(0, ACBDrumVoice::MAX_MIXER_LEVEL,
                              static_cast<int>(std::round(voice.getLevel() * static_cast<float>(ACBDrumVoice::MAX_MIXER_LEVEL))));
    std::array<ParamBar, 6> bars = {{
        { "TUNE",  voice.getTune(),  juce::String::formatted("%+.1f", semi) },
        { "DECAY", voice.getDecay(), juce::String::formatted("%d", static_cast<int>(std::round(voice.getDecay() * 127.0f))) },
        { "REV",   revVal,           juce::String::formatted("%d%%", static_cast<int>(std::round(revVal * 100.0f))) },
        { "DLY",   dlyVal,           juce::String::formatted("%d%%", static_cast<int>(std::round(dlyVal * 100.0f))) },
        { "CTRL",  voice.getCtrl(),  juce::String::formatted("%d", static_cast<int>(std::round(voice.getCtrl() * 127.0f))) },
        { "LEVEL", voice.getLevel(), juce::String::formatted("%d", lvl150) }
    }};

    float barW = leftPane.getWidth() / static_cast<float>(bars.size());
    for (size_t i = 0; i < bars.size(); ++i) {
        auto slot = leftPane.removeFromLeft(barW).reduced(1.5f, 0.0f);
        g.setColour((i == 2 || i == 3) ? juce::Colour(0xff68ffb8) : juce::Colour(0xff9ad8ee));
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.drawText(bars[i].name, slot.removeFromTop(12.0f), juce::Justification::centred, false);

        auto valLabel = slot.removeFromBottom(12.0f);
        g.setColour(juce::Colour(0xffe8fcff));
        g.drawText(bars[i].text, valLabel, juce::Justification::centred, false);

        auto meterRect = slot.reduced(5.0f, 1.0f);
        g.setColour(juce::Colour(0xff0b2330));
        g.fillRoundedRectangle(meterRect, 2.0f);
        float fh = meterRect.getHeight() * juce::jlimit(0.0f, 1.0f, bars[i].val);
        g.setColour(chCol.withAlpha(0.85f));
        g.fillRoundedRectangle(meterRect.getX(), meterRect.getBottom() - fh, meterRect.getWidth(), fh, 2.0f);
    }

    // 4. Right Pane: Real-time Waveform & Envelope Graph + Drag & Drop Sample Zone
    g.setColour(juce::Colour(0xff06131c));
    g.fillRoundedRectangle(rightPane, 3.0f);
    g.setColour(juce::Colour(0xff194961));
    g.drawRoundedRectangle(rightPane, 3.0f, 1.0f);

    // Center zero-line
    float midY = rightPane.getCentreY();
    g.setColour(juce::Colour(0xff143b4f));
    g.drawHorizontalLine(static_cast<int>(midY), rightPane.getX() + 2.0f, rightPane.getRight() - 2.0f);

    // Draw selected channel's 128-point waveform
    const auto& wf = voice.getWaveformPreview();
    if (!wf.empty()) {
        juce::Path wavePath;
        float w = rightPane.getWidth() - 8.0f;
        float h = rightPane.getHeight() * 0.42f;
        float startX = rightPane.getX() + 4.0f;
        for (size_t i = 0; i < wf.size(); ++i) {
            float px = startX + (static_cast<float>(i) / static_cast<float>(wf.size() - 1)) * w;
            float envAtten = std::exp(-static_cast<float>(i) / (25.0f + voice.getDecay() * 110.0f));
            float py = midY - wf[i] * envAtten * h;
            if (i == 0) wavePath.startNewSubPath(px, midY);
            wavePath.lineTo(px, py);
        }
        wavePath.lineTo(startX + w, midY);

        g.setColour(chCol.withAlpha(0.22f));
        g.fillPath(wavePath);
        g.setColour(chCol);
        g.strokePath(wavePath, juce::PathStrokeType(1.4f));
    }

    // Overlay live master output oscilloscope in cyan
    std::array<float, 128> scope {};
    engine.getScopeSnapshot(scope);
    juce::Path scopePath;
    float sw = rightPane.getWidth() - 8.0f;
    float sh = rightPane.getHeight() * 0.35f;
    float sx0 = rightPane.getX() + 4.0f;
    for (size_t i = 0; i < scope.size(); ++i) {
        float px = sx0 + (static_cast<float>(i) / 127.0f) * sw;
        float py = midY - juce::jlimit(-1.0f, 1.0f, scope[i]) * sh;
        if (i == 0) scopePath.startNewSubPath(px, py);
        else scopePath.lineTo(px, py);
    }
    g.setColour(juce::Colour(0xff42ffd4).withAlpha(0.65f));
    g.strokePath(scopePath, juce::PathStrokeType(1.1f));

    // Top-right label inside waveform box
    g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    g.setColour(juce::Colour(0xff9ff9ff).withAlpha(0.9f));
    g.drawText(tr("WAVEFORM / DRAG & DROP WAV HERE", "ONDA / ARRASTE UM WAV PARA AQUI"),
               rightPane.reduced(5.0f, 3.0f), juce::Justification::topRight, true);

    // 5. Recent Parameter Edit Popup Overlay (shown for 1.8 seconds when a knob/fader is moved)
    juce::uint32 nowMs = juce::Time::getMillisecondCounter();
    if (processor.getPopupTitle().isNotEmpty() && (nowMs - processor.getPopupTimestampMs()) < 1800u) {
        auto popRect = screenRect.withSizeKeepingCentre(230.0f, 44.0f);
        g.setColour(juce::Colour(0xf2071b26));
        g.fillRoundedRectangle(popRect, 4.0f);
        g.setColour(juce::Colour(0xff38ff9c));
        g.drawRoundedRectangle(popRect, 4.0f, 1.5f);

        g.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::bold)));
        g.setColour(juce::Colours::white);
        g.drawText(processor.getPopupTitle() + ": " + processor.getPopupValueText(),
                   popRect.reduced(8.0f, 5.0f).removeFromTop(18.0f),
                   juce::Justification::centred, true);

        auto barArea = popRect.reduced(14.0f, 7.0f).removeFromBottom(10.0f);
        g.setColour(juce::Colour(0xff103647));
        g.fillRoundedRectangle(barArea, 3.0f);
        g.setColour(juce::Colour(0xff38ff9c));
        g.fillRoundedRectangle(barArea.getX(), barArea.getY(),
                               barArea.getWidth() * processor.getPopupNormValue(), barArea.getHeight(), 3.0f);
    }
}

} // namespace ReplicantTR8S
