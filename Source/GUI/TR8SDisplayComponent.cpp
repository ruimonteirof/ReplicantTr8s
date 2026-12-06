#include "TR8SDisplayComponent.h"
#include "TR8SLookAndFeel.h"
#include "TR8SUiSettings.h"
#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>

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
        btn->setColour(juce::TextButton::buttonColourId, juce::Colour(0xff161e27));
        btn->setColour(juce::TextButton::textColourOffId, juce::Colour(0xffb6e6f2));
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
        quickKitButtons[static_cast<size_t>(i)].button.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff161e27));
        quickKitButtons[static_cast<size_t>(i)].button.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffd9e6f0));
        addAndMakeVisible(quickKitButtons[static_cast<size_t>(i)].button);
    }

    // Sample Loader Controls
    loadSampleBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff10343c));
    loadSampleBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff4dffd8));
    loadSampleBtn.onClick = [this]() {
        openSampleFileChooserForChannel(processor.getEngine().getSelectedChannel());
    };
    addAndMakeVisible(loadSampleBtn);

    libBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff3d2d0f));
    libBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffffc83b));
    libBtn.onClick = [this]() { if (onOpenLibrary) onOpenLibrary(); };
    addAndMakeVisible(libBtn);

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
    libBtn.setButtonText(tr("LIBRARY", "BIBLIOT."));
    libBtn.setTooltip(tr("Browse your own sample folder (for example house drum one-shots) and load onto the selected instrument",
                         "Percorrer a sua pasta de amostras (por exemplo bateria de house) e carregar no instrumento selecionado"));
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

void TR8SDisplayComponent::loadLibrarySample(const juce::File& file) {
    auto& eng = processor.getEngine();
    const int ch = eng.getSelectedChannel();
    if (eng.loadSampleForChannel(ch, file)) {
        eng.triggerChannel(ch, 0.95f, false);
        processor.notifyParameterPopup(
            juce::String(TR8SFirmware::CHANNEL_NAMES[ch]) + tr(" SAMPLE LOADED", " AMOSTRA CARREGADA"),
            file.getFileName(), 1.0f);
        refreshSelectorsFromEngine();
        if (onStateChanged) onStateChanged();
    }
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

namespace {
constexpr int kScreenH = 272; // altura do painel do visor; por baixo ficam os controlos de navegacao

// Paleta do visor: grafite azulado com acentos ciano e a cor do canal
const juce::Colour kPanelTop(0xff141b23);
const juce::Colour kPanelBot(0xff0b1015);
const juce::Colour kPanelLine(0xff2a3745);
const juce::Colour kTextMain(0xffeaf2f8);
const juce::Colour kTextDim(0xff8696a6);
const juce::Colour kAccent(0xff4dd8ff);
} // namespace

void TR8SDisplayComponent::resized() {
    auto b = getLocalBounds();
    b.removeFromTop(kScreenH);
    b.removeFromTop(10);

    const int rowH = 28;
    const int gap = 5;

    // Linha 1: [<] KIT [>] [PESQ.]
    auto row = b.removeFromTop(rowH);
    prevKitBtn.setBounds(row.removeFromLeft(28));
    row.removeFromLeft(4);
    findKitBtn.setBounds(row.removeFromRight(56));
    row.removeFromRight(4);
    nextKitBtn.setBounds(row.removeFromRight(28));
    row.removeFromRight(4);
    kitCombo.setBounds(row);

    b.removeFromTop(gap);
    // Linha 2: [<] PADRAO [>] [PESQ.]
    row = b.removeFromTop(rowH);
    prevPtnBtn.setBounds(row.removeFromLeft(28));
    row.removeFromLeft(4);
    findPtnBtn.setBounds(row.removeFromRight(56));
    row.removeFromRight(4);
    nextPtnBtn.setBounds(row.removeFromRight(28));
    row.removeFromRight(4);
    patternCombo.setBounds(row);

    b.removeFromTop(gap);
    // Linha 3: tone do instrumento selecionado
    toneCombo.setBounds(b.removeFromTop(rowH));

    b.removeFromTop(gap);
    // Linha 4: kits rapidos (808, 909, 707, 727, 606, CR-78, FM)
    row = b.removeFromTop(rowH);
    const int qBtnW = row.getWidth() / 7;
    for (int i = 0; i < 7; ++i)
        quickKitButtons[static_cast<size_t>(i)].button.setBounds(row.removeFromLeft(qBtnW).reduced(2, 0));

    b.removeFromTop(gap);
    // Linha 5: amostra do utilizador
    row = b.removeFromTop(rowH);
    clearSampleBtn.setBounds(row.removeFromRight(46));
    row.removeFromRight(4);
    reverseSampleBtn.setBounds(row.removeFromRight(46));
    row.removeFromRight(4);
    libBtn.setBounds(row.removeFromLeft(92));
    row.removeFromLeft(4);
    loadSampleBtn.setBounds(row);
}

void TR8SDisplayComponent::paint(juce::Graphics& g) {
    const auto& engine = processor.getEngine();
    const int selCh = engine.getSelectedChannel();
    const auto& voice = engine.getVoice(selCh);
    const auto& tone = TR8SFirmware::FACTORY_TONES[voice.getToneId()];
    const juce::Colour chCol = TR8SLookAndFeel::getChannelColour(selCh);

    // 1. Painel de vidro escuro com um leve brilho da cor do canal no topo
    auto panel = getLocalBounds().toFloat().removeFromTop(static_cast<float>(kScreenH));
    juce::ColourGradient bg(kPanelTop, panel.getX(), panel.getY(), kPanelBot, panel.getX(), panel.getBottom(), false);
    g.setGradientFill(bg);
    g.fillRoundedRectangle(panel, 16.0f);
    {
        juce::ColourGradient glow(chCol.withAlpha(0.16f), panel.getX() + 60.0f, panel.getY(),
                                  chCol.withAlpha(0.0f), panel.getX() + 60.0f, panel.getY() + 120.0f, false);
        g.setGradientFill(glow);
        g.fillRoundedRectangle(panel, 16.0f);
    }
    g.setColour(kPanelLine);
    g.drawRoundedRectangle(panel.reduced(0.5f), 16.0f, 1.2f);

    auto inner = panel.reduced(16.0f, 13.0f);

    // 2. Cabecalho: padrao (esquerda) e variacao com posicao (direita)
    auto head = inner.removeFromTop(24.0f);
    {
        const juce::String code = "PTN " + engine.getCurrentPatternCode();
        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        const float codeW = 58.0f;
        auto pill = head.removeFromLeft(codeW);
        g.setColour(kAccent.withAlpha(0.16f));
        g.fillRoundedRectangle(pill, 12.0f);
        g.setColour(kAccent);
        g.drawText(code, pill, juce::Justification::centred, false);

        auto right = head.removeFromRight(112.0f);
        auto varPill = right.removeFromLeft(48.0f);
        g.setColour(juce::Colours::white.withAlpha(0.10f));
        g.fillRoundedRectangle(varPill, 12.0f);
        g.setColour(kTextMain);
        g.drawText(juce::String("VAR ") + juce::String::charToString(static_cast<juce::juce_wchar>('A' + engine.getCurrentVariation())),
                   varPill, juce::Justification::centred, false);
        g.setColour(kTextDim);
        g.drawText(juce::String::formatted("%02d / 16", engine.getCurrentStep() + 1), right, juce::Justification::centredRight, false);

        head.removeFromLeft(8.0f);
        g.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
        g.setColour(kTextMain);
        g.drawText(engine.getCurrentPatternName(), head, juce::Justification::centredLeft, true);
    }

    // 3. Kit
    inner.removeFromTop(8.0f);
    {
        auto kitRow = inner.removeFromTop(18.0f);
        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        g.setColour(kTextDim);
        const juce::String kitNo = "KIT " + juce::String::formatted("%03d", engine.getCurrentKitIndex() + 1);
        g.drawText(kitNo, kitRow.removeFromLeft(62.0f), juce::Justification::centredLeft, false);
        g.setFont(juce::Font(juce::FontOptions(13.0f)));
        g.setColour(juce::Colour(0xffc7d3de));
        g.drawText(engine.getCurrentKitName(), kitRow, juce::Justification::centredLeft, true);
    }
    inner.removeFromTop(8.0f);

    // 4. Instrumento selecionado: pastilha com a sigla e nome, origem do som
    {
        auto blk = inner.removeFromTop(52.0f);
        auto tile = blk.removeFromLeft(52.0f);
        g.setColour(chCol.withAlpha(0.14f));
        g.fillRoundedRectangle(tile.expanded(2.0f), 14.0f);
        g.setColour(chCol.withAlpha(0.20f));
        g.fillRoundedRectangle(tile, 12.0f);
        g.setColour(chCol);
        g.drawRoundedRectangle(tile, 12.0f, 1.5f);
        g.setFont(juce::Font(juce::FontOptions(23.0f, juce::Font::bold)));
        g.drawText(juce::String(TR8SFirmware::CHANNEL_NAMES[selCh]), tile, juce::Justification::centred, false);

        blk.removeFromLeft(12.0f);
        auto top = blk.removeFromTop(26.0f);
        g.setFont(juce::Font(juce::FontOptions(18.0f, juce::Font::bold)));
        g.setColour(kTextMain);
        g.drawText(juce::String(TR8SFirmware::CHANNEL_FULL_NAMES[selCh]), top, juce::Justification::centredLeft, true);

        juce::String srcBadge;
        juce::String instName;
        if (voice.hasCustomSample()) {
            srcBadge = voice.isSampleReversed() ? tr("SAMPLE REV", "AMOSTRA REV") : tr("SAMPLE", "AMOSTRA");
            instName = voice.getCustomSampleName();
        } else {
            srcBadge = (tone.engineType == 1) ? "ACB" : (tone.engineType == 3 ? "FM" : "PCM");
            instName = juce::String::formatted("%03d  ", tone.id) + juce::String(tone.name);
        }
        const juce::Colour badgeCol = voice.hasCustomSample() ? juce::Colour(0xffffb82b) : kAccent;
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        const float bw = voice.hasCustomSample() ? 78.0f : 40.0f;
        auto badge = blk.removeFromLeft(bw).withSizeKeepingCentre(bw, 18.0f);
        g.setColour(badgeCol.withAlpha(0.16f));
        g.fillRoundedRectangle(badge, 9.0f);
        g.setColour(badgeCol);
        g.drawText(srcBadge, badge, juce::Justification::centred, false);
        blk.removeFromLeft(8.0f);
        g.setFont(juce::Font(juce::FontOptions(13.0f)));
        g.setColour(voice.hasCustomSample() ? juce::Colour(0xffffd27a) : juce::Colour(0xffc7d3de));
        g.drawText(instName, blk, juce::Justification::centredLeft, true);
    }
    inner.removeFromTop(8.0f);

    // 5. Parametros: seis barras finas com valor
    struct ParamBar { const char* name; float val; juce::String text; };
    const float semi = (voice.getTune() - 0.5f) * 24.0f;
    const float revVal = engine.getChannelReverbSend(selCh);
    const float dlyVal = engine.getChannelDelaySend(selCh);
    const int lvl150 = juce::jlimit(0, ACBDrumVoice::MAX_MIXER_LEVEL,
                                    static_cast<int>(std::round(voice.getLevel() * static_cast<float>(ACBDrumVoice::MAX_MIXER_LEVEL))));
    std::array<ParamBar, 6> bars = {{
        { "TUNE",  voice.getTune(),  juce::String::formatted("%+.1f", semi) },
        { "DECAY", voice.getDecay(), juce::String::formatted("%d", static_cast<int>(std::round(voice.getDecay() * 127.0f))) },
        { "REV",   revVal,           juce::String::formatted("%d%%", static_cast<int>(std::round(revVal * 100.0f))) },
        { "DLY",   dlyVal,           juce::String::formatted("%d%%", static_cast<int>(std::round(dlyVal * 100.0f))) },
        { "CTRL",  voice.getCtrl(),  juce::String::formatted("%d", static_cast<int>(std::round(voice.getCtrl() * 127.0f))) },
        { "LEVEL", voice.getLevel(), juce::String::formatted("%d", lvl150) }
    }};

    auto barsArea = inner.removeFromTop(60.0f);
    const float slotW = barsArea.getWidth() / static_cast<float>(bars.size());
    for (size_t i = 0; i < bars.size(); ++i) {
        auto slot = barsArea.removeFromLeft(slotW);
        g.setColour(kTextDim);
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        g.drawText(bars[i].name, slot.removeFromTop(13.0f), juce::Justification::centred, false);

        g.setColour(kTextMain);
        g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
        g.drawText(bars[i].text, slot.removeFromBottom(14.0f), juce::Justification::centred, false);

        auto track = slot.withSizeKeepingCentre(8.0f, slot.getHeight() - 4.0f);
        g.setColour(juce::Colours::white.withAlpha(0.09f));
        g.fillRoundedRectangle(track, 4.0f);
        const float fh = juce::jmax(8.0f, track.getHeight() * juce::jlimit(0.0f, 1.0f, bars[i].val));
        juce::Rectangle<float> fill(track.getX(), track.getBottom() - fh, track.getWidth(), fh);
        juce::ColourGradient fg(chCol, fill.getX(), fill.getY(), chCol.withAlpha(0.45f), fill.getX(), fill.getBottom(), false);
        g.setGradientFill(fg);
        g.fillRoundedRectangle(fill, 4.0f);
    }
    inner.removeFromTop(8.0f);

    // 6. Forma de onda do instrumento (preenchimento simetrico) e osciloscopio da saida
    auto wavePane = inner;
    g.setColour(juce::Colour(0xff0a0f14));
    g.fillRoundedRectangle(wavePane, 10.0f);
    g.setColour(juce::Colours::white.withAlpha(0.07f));
    g.drawRoundedRectangle(wavePane, 10.0f, 1.0f);

    const float midY = wavePane.getCentreY();
    const auto& wf = voice.getWaveformPreview();
    if (!wf.empty()) {
        juce::Path top, bottom;
        const float w = wavePane.getWidth() - 20.0f;
        const float h = wavePane.getHeight() * 0.40f;
        const float startX = wavePane.getX() + 10.0f;
        top.startNewSubPath(startX, midY);
        bottom.startNewSubPath(startX, midY);
        for (size_t i = 0; i < wf.size(); ++i) {
            const float px = startX + (static_cast<float>(i) / static_cast<float>(wf.size() - 1)) * w;
            const float envAtten = std::exp(-static_cast<float>(i) / (25.0f + voice.getDecay() * 110.0f));
            const float amp = std::abs(wf[i]) * envAtten * h;
            top.lineTo(px, midY - amp);
            bottom.lineTo(px, midY + amp);
        }
        top.lineTo(startX + w, midY);
        bottom.lineTo(startX + w, midY);
        g.setColour(chCol.withAlpha(0.28f));
        g.fillPath(top);
        g.fillPath(bottom);
        g.setColour(chCol.withAlpha(0.95f));
        g.strokePath(top, juce::PathStrokeType(1.3f));
        g.strokePath(bottom, juce::PathStrokeType(1.3f));
    }

    std::array<float, 128> scope {};
    engine.getScopeSnapshot(scope);
    juce::Path scopePath;
    const float sw = wavePane.getWidth() - 20.0f;
    const float sh = wavePane.getHeight() * 0.36f;
    const float sx0 = wavePane.getX() + 10.0f;
    for (size_t i = 0; i < scope.size(); ++i) {
        const float px = sx0 + (static_cast<float>(i) / 127.0f) * sw;
        const float py = midY - juce::jlimit(-1.0f, 1.0f, scope[i]) * sh;
        if (i == 0) scopePath.startNewSubPath(px, py);
        else scopePath.lineTo(px, py);
    }
    g.setColour(juce::Colours::white.withAlpha(0.55f));
    g.strokePath(scopePath, juce::PathStrokeType(1.1f));

    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
    g.setColour(kTextDim.withAlpha(0.9f));
    g.drawText(tr("DROP A WAV HERE", "ARRASTE UM WAV PARA AQUI"),
               wavePane.reduced(10.0f, 3.0f), juce::Justification::bottomRight, true);

    // 7. Aviso temporario ao mexer num parametro (1,8 s)
    const juce::uint32 nowMs = juce::Time::getMillisecondCounter();
    if (processor.getPopupTitle().isNotEmpty() && (nowMs - processor.getPopupTimestampMs()) < 1800u) {
        auto popRect = panel.withSizeKeepingCentre(260.0f, 50.0f);
        g.setColour(juce::Colour(0xf2070b0f));
        g.fillRoundedRectangle(popRect, 12.0f);
        g.setColour(kAccent);
        g.drawRoundedRectangle(popRect, 12.0f, 1.3f);

        g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
        g.setColour(juce::Colours::white);
        g.drawText(processor.getPopupTitle() + ": " + processor.getPopupValueText(),
                   popRect.reduced(10.0f, 6.0f).removeFromTop(20.0f),
                   juce::Justification::centred, true);

        auto barArea = popRect.reduced(16.0f, 8.0f).removeFromBottom(8.0f);
        g.setColour(juce::Colours::white.withAlpha(0.12f));
        g.fillRoundedRectangle(barArea, 4.0f);
        g.setColour(kAccent);
        g.fillRoundedRectangle(barArea.getX(), barArea.getY(),
                               barArea.getWidth() * processor.getPopupNormValue(), barArea.getHeight(), 4.0f);
    }
}

} // namespace ReplicantTR8S
