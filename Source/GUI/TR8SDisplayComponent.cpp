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

// ----------------------------------------------------------------------------
// Biblioteca de amostras do utilizador: percorre uma pasta (e subpastas) em segundo plano,
// filtra por texto e carrega a amostra escolhida no instrumento selecionado. Serve para
// juntar bancos de sons proprios, por exemplo bateria de house em WAV.
// ----------------------------------------------------------------------------
class SampleLibraryBrowser : public juce::Component,
                             private juce::ListBoxModel,
                             private juce::TextEditor::Listener {
public:
    SampleLibraryBrowser(juce::File folderIn, juce::String targetName,
                         std::function<void(const juce::File&)> pickCallback,
                         std::function<void()> changeFolderCallback)
        : folder(std::move(folderIn)),
          target(std::move(targetName)),
          onPick(std::move(pickCallback)),
          onChangeFolder(std::move(changeFolderCallback))
    {
        searchBox.setTextToShowWhenEmpty(tr("Search: kick, clap, hat, 909...", "Pesquisar: kick, clap, hat, 909..."),
                                         juce::Colour(0xff7b8a99));
        searchBox.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff0b1218));
        searchBox.setColour(juce::TextEditor::textColourId, juce::Colour(0xffd0f4ff));
        searchBox.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff24485c));
        searchBox.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xff38ff9c));
        searchBox.setFont(juce::Font(juce::FontOptions(15.0f)));
        searchBox.addListener(this);
        addAndMakeVisible(searchBox);

        changeBtn.setButtonText(tr("CHANGE FOLDER", "MUDAR PASTA"));
        changeBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff14222e));
        changeBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffffc83b));
        changeBtn.onClick = [this] { if (onChangeFolder) onChangeFolder(); };
        addAndMakeVisible(changeBtn);

        list.setModel(this);
        list.setRowHeight(24);
        list.setColour(juce::ListBox::backgroundColourId, juce::Colour(0xff0b1218));
        list.setColour(juce::ListBox::outlineColourId, juce::Colour(0xff24485c));
        list.setOutlineThickness(1);
        addAndMakeVisible(list);

        setSize(480, 520);
        startScan();
    }

    ~SampleLibraryBrowser() override {
        if (cancelFlag != nullptr)
            cancelFlag->store(true);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff101820));
        auto b = getLocalBounds().reduced(10);
        b.removeFromTop(30 + 6 + 28 + 6);
        auto status = b.removeFromBottom(34);
        g.setFont(juce::Font(juce::FontOptions(12.0f)));
        g.setColour(juce::Colour(0xff9fb4c4));
        g.drawFittedText((scanning ? tr("Scanning folder...", "A ler a pasta...")
                                   : juce::String(visible.size()) + " / " + juce::String(allFiles.size())
                                         + tr(" files", " ficheiros"))
                             + "   |   " + tr("Selecting loads onto ", "Escolher carrega em ") + target
                             + tr(". Up and down arrows browse.", ". As setas cima e baixo percorrem a lista."),
                         status, juce::Justification::centredLeft, 2, 1.0f);
    }

    void resized() override {
        auto b = getLocalBounds().reduced(10);
        searchBox.setBounds(b.removeFromTop(30));
        b.removeFromTop(6);
        changeBtn.setBounds(b.removeFromTop(28));
        b.removeFromTop(6);
        b.removeFromBottom(34);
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
    void startScan() {
        if (cancelFlag != nullptr)
            cancelFlag->store(true);
        cancelFlag = std::make_shared<std::atomic<bool>>(false);
        scanning = true;
        allFiles.clear();
        names.clear();
        applyFilter();

        auto flag = cancelFlag;
        const juce::File root = folder;
        juce::Component::SafePointer<SampleLibraryBrowser> safe(this);
        juce::Thread::launch([flag, root, safe] {
            juce::Array<juce::File> found;
            for (const auto& entry : juce::RangedDirectoryIterator(root, true, "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg",
                                                                   juce::File::findFiles)) {
                if (flag->load())
                    return;
                found.add(entry.getFile());
                if (found.size() >= 20000)
                    break;
            }
            std::sort(found.begin(), found.end(), [](const juce::File& a, const juce::File& b) {
                return a.getFullPathName().compareNatural(b.getFullPathName()) < 0;
            });
            juce::MessageManager::callAsync([safe, flag, found] {
                if (safe != nullptr && !flag->load())
                    safe->scanFinished(found);
            });
        });
    }

    void scanFinished(const juce::Array<juce::File>& found) {
        allFiles = found;
        names.clear();
        for (const auto& f : allFiles) {
            juce::String rel = f.getRelativePathFrom(folder).replaceCharacter('\\', '/');
            names.add(rel.upToLastOccurrenceOf(".", false, false).replace("/", "  /  "));
        }
        scanning = false;
        applyFilter();
    }

    // ListBoxModel
    int getNumRows() override { return visible.size(); }

    void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) override {
        if (!juce::isPositiveAndBelow(row, visible.size()))
            return;
        if (selected)
            g.fillAll(juce::Colour(0xff1f5a73));
        else if (row % 2 == 1)
            g.fillAll(juce::Colour(0x0cffffff));
        g.setColour(selected ? juce::Colours::white : juce::Colour(0xffd0f4ff));
        g.setFont(juce::Font(juce::FontOptions(13.5f)));
        g.drawText(names[visible[row]], 10, 0, w - 14, h, juce::Justification::centredLeft, true);
    }

    void selectedRowsChanged(int lastRowSelected) override {
        if (!juce::isPositiveAndBelow(lastRowSelected, visible.size()))
            return;
        if (onPick)
            onPick(allFiles[visible[lastRowSelected]]);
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
        const auto tokens = juce::StringArray::fromTokens(searchBox.getText().trim(), " ", "");
        visible.clear();
        for (int i = 0; i < names.size(); ++i) {
            bool ok = true;
            for (const auto& t : tokens)
                if (t.isNotEmpty() && !names[i].containsIgnoreCase(t)) { ok = false; break; }
            if (ok)
                visible.add(i);
        }
        list.deselectAllRows();
        list.updateContent();
        list.repaint();
        repaint();
    }

    juce::File folder;
    juce::String target;
    std::function<void(const juce::File&)> onPick;
    std::function<void()> onChangeFolder;

    juce::Array<juce::File> allFiles;
    juce::StringArray names;
    juce::Array<int> visible;
    bool scanning = false;
    std::shared_ptr<std::atomic<bool>> cancelFlag;

    juce::TextEditor searchBox;
    juce::TextButton changeBtn;
    juce::ListBox list { "samplelib", nullptr };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SampleLibraryBrowser)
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

    libBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff3a2a10));
    libBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffffc83b));
    libBtn.onClick = [this]() { openSampleLibrary(); };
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

void TR8SDisplayComponent::openSampleLibrary() {
    const juce::File dir(UiSettings::get("sampleLibDir", ""));
    if (!dir.isDirectory()) {
        chooseLibraryFolder();
        return;
    }

    const int ch = processor.getEngine().getSelectedChannel();
    auto content = std::make_unique<SampleLibraryBrowser>(
        dir, juce::String(TR8SFirmware::CHANNEL_NAMES[ch]) + " - " + juce::String(TR8SFirmware::CHANNEL_FULL_NAMES[ch]),
        [safe = juce::Component::SafePointer<TR8SDisplayComponent>(this)](const juce::File& f) {
            if (safe != nullptr)
                safe->loadLibrarySample(f);
        },
        [safe = juce::Component::SafePointer<TR8SDisplayComponent>(this)]() {
            if (safe == nullptr)
                return;
            // Fecha a janela e abre o seletor de pasta fora dela
            juce::MessageManager::callAsync([safe] {
                if (safe != nullptr)
                    safe->chooseLibraryFolder();
            });
        });

    auto* raw = content.release();
    juce::CallOutBox::launchAsynchronously(std::unique_ptr<juce::Component>(raw),
                                           getScreenBounds().removeFromBottom(60), nullptr);
}

void TR8SDisplayComponent::chooseLibraryFolder() {
    juce::File start(UiSettings::get("sampleLibDir", ""));
    if (!start.isDirectory())
        start = juce::File::getSpecialLocation(juce::File::userMusicDirectory);

    folderChooser = std::make_unique<juce::FileChooser>(
        tr("Choose the folder with your samples (subfolders are included)",
           "Escolha a pasta com as suas amostras (as subpastas s\303\243o inclu\303\255das)"), start);
    folderChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                               [safe = juce::Component::SafePointer<TR8SDisplayComponent>(this)](const juce::FileChooser& fc) {
        if (safe == nullptr)
            return;
        const auto result = fc.getResult();
        if (result.isDirectory()) {
            UiSettings::set("sampleLibDir", result.getFullPathName());
            safe->openSampleLibrary();
        }
    });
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
constexpr int kScreenH = 214; // altura do ecra LCD; por baixo ficam os controlos de navegacao

// Paleta do ecra: verde amarelado sobre fundo escuro, como num LCD de caixa de ritmos
const juce::Colour kLcdBgTop(0xff161c07);
const juce::Colour kLcdBgBot(0xff0c1004);
const juce::Colour kLcdLine(0xff4c5a12);
const juce::Colour kLcdText(0xffe6f23a);
const juce::Colour kLcdTextDim(0xffb8c43a);
const juce::Colour kLcdRibbon(0xff2a3309);
const juce::Colour kLcdPane(0xff0e1305);
} // namespace

void TR8SDisplayComponent::resized() {
    auto b = getLocalBounds().reduced(8, 6);
    b.removeFromTop(kScreenH);
    b.removeFromTop(8);

    const int rowH = 26;
    const int gap = 5;

    // Linha 1: [<] KIT [>] [PESQ.]
    auto row = b.removeFromTop(rowH);
    prevKitBtn.setBounds(row.removeFromLeft(26));
    row.removeFromLeft(3);
    findKitBtn.setBounds(row.removeFromRight(52));
    row.removeFromRight(3);
    nextKitBtn.setBounds(row.removeFromRight(26));
    row.removeFromRight(3);
    kitCombo.setBounds(row);

    b.removeFromTop(gap);
    // Linha 2: [<] PADRAO [>] [PESQ.]
    row = b.removeFromTop(rowH);
    prevPtnBtn.setBounds(row.removeFromLeft(26));
    row.removeFromLeft(3);
    findPtnBtn.setBounds(row.removeFromRight(52));
    row.removeFromRight(3);
    nextPtnBtn.setBounds(row.removeFromRight(26));
    row.removeFromRight(3);
    patternCombo.setBounds(row);

    b.removeFromTop(gap);
    // Linha 3: tone do instrumento selecionado
    toneCombo.setBounds(b.removeFromTop(rowH));

    b.removeFromTop(gap);
    // Linha 4: kits rapidos (808, 909, 707, 727, 606, CR-78, FM)
    row = b.removeFromTop(rowH);
    const int qBtnW = row.getWidth() / 7;
    for (int i = 0; i < 7; ++i)
        quickKitButtons[static_cast<size_t>(i)].button.setBounds(row.removeFromLeft(qBtnW).reduced(1, 0));

    b.removeFromTop(gap);
    // Linha 5: amostra do utilizador
    row = b.removeFromTop(rowH);
    clearSampleBtn.setBounds(row.removeFromRight(46));
    row.removeFromRight(3);
    reverseSampleBtn.setBounds(row.removeFromRight(46));
    row.removeFromRight(3);
    libBtn.setBounds(row.removeFromLeft(86));
    row.removeFromLeft(3);
    loadSampleBtn.setBounds(row);
}

void TR8SDisplayComponent::paint(juce::Graphics& g) {
    auto fullBounds = getLocalBounds().toFloat();

    // 1. Moldura preta brilhante em redor do ecra
    g.setColour(juce::Colour(0xff06090c));
    g.fillRoundedRectangle(fullBounds, 6.0f);
    g.setColour(juce::Colour(0xff2c3844));
    g.drawRoundedRectangle(fullBounds.reduced(0.5f), 6.0f, 1.5f);

    auto screenRect = fullBounds.reduced(8.0f, 6.0f).removeFromTop(static_cast<float>(kScreenH));

    juce::ColourGradient lcdGrad(kLcdBgTop, screenRect.getX(), screenRect.getY(),
                                 kLcdBgBot, screenRect.getX(), screenRect.getBottom(), false);
    g.setGradientFill(lcdGrad);
    g.fillRoundedRectangle(screenRect, 4.0f);

    g.setColour(juce::Colour(0xff222a08).withAlpha(0.5f));
    for (float sy = screenRect.getY() + 2.0f; sy < screenRect.getBottom(); sy += 3.0f)
        g.drawHorizontalLine(static_cast<int>(sy), screenRect.getX() + 2.0f, screenRect.getRight() - 2.0f);

    g.setColour(kLcdLine);
    g.drawRoundedRectangle(screenRect, 4.0f, 1.2f);

    const auto& engine = processor.getEngine();
    const int selCh = engine.getSelectedChannel();
    const auto& voice = engine.getVoice(selCh);
    const auto& tone = TR8SFirmware::FACTORY_TONES[voice.getToneId()];
    const juce::Colour chCol = TR8SLookAndFeel::getChannelColour(selCh);

    auto inner = screenRect.reduced(7.0f, 5.0f);

    // 2. Linha de estado 1: padrao e posicao
    auto line = inner.removeFromTop(17.0f);
    g.setColour(kLcdRibbon);
    g.fillRoundedRectangle(line, 2.5f);
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.setColour(kLcdText);
    g.drawText("PTN " + engine.getCurrentPatternCode() + "  " + engine.getCurrentPatternName(),
               line.reduced(6.0f, 0.0f), juce::Justification::centredLeft, true);
    g.setColour(juce::Colour(0xff9dff6a));
    g.drawText(juce::String::formatted("VAR [%c]  %02d/16", 'A' + engine.getCurrentVariation(), engine.getCurrentStep() + 1),
               line.reduced(6.0f, 0.0f), juce::Justification::centredRight, false);

    inner.removeFromTop(3.0f);
    // Linha de estado 2: kit
    line = inner.removeFromTop(17.0f);
    g.setColour(kLcdRibbon);
    g.fillRoundedRectangle(line, 2.5f);
    g.setColour(kLcdText);
    g.drawText("KIT " + juce::String::formatted("%03d", engine.getCurrentKitIndex() + 1) + "  " + engine.getCurrentKitName(),
               line.reduced(6.0f, 0.0f), juce::Justification::centredLeft, true);

    inner.removeFromTop(5.0f);

    // 3. Canal selecionado e tone / amostra
    g.setColour(chCol);
    g.setFont(juce::Font(juce::FontOptions(14.5f, juce::Font::bold)));
    g.drawText(juce::String::formatted("CH %02d [", selCh + 1)
               + juce::String(TR8SFirmware::CHANNEL_NAMES[selCh]) + "] - "
               + juce::String(TR8SFirmware::CHANNEL_FULL_NAMES[selCh]),
               inner.removeFromTop(19.0f), juce::Justification::centredLeft, true);

    juce::String srcBadge;
    juce::String instName;
    if (voice.hasCustomSample()) {
        srcBadge = voice.isSampleReversed() ? tr("USER SMP [REV]", "AMOSTRA [REV]") : tr("USER SAMPLE", "AMOSTRA");
        instName = voice.getCustomSampleName();
    } else {
        srcBadge = (tone.engineType == 1) ? "ACB CIRCUIT" : (tone.engineType == 3 ? "FM 2-OP" : "PCM SYNTH");
        instName = juce::String::formatted("%03d: ", tone.id) + juce::String(tone.name);
    }
    g.setColour(voice.hasCustomSample() ? juce::Colour(0xffffb82b) : kLcdText);
    g.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::bold)));
    g.drawText(srcBadge + "  >>  " + instName, inner.removeFromTop(17.0f), juce::Justification::centredLeft, true);

    inner.removeFromTop(3.0f);

    // 4. Barras de parametros (TUNE, DECAY, REV, DLY, CTRL, LEVEL 0..150)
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
    const float barW = barsArea.getWidth() / static_cast<float>(bars.size());
    for (size_t i = 0; i < bars.size(); ++i) {
        auto slot = barsArea.removeFromLeft(barW).reduced(2.0f, 0.0f);
        g.setColour(kLcdTextDim);
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.drawText(bars[i].name, slot.removeFromTop(12.0f), juce::Justification::centred, false);

        auto valLabel = slot.removeFromBottom(12.0f);
        g.setColour(juce::Colour(0xfff4ffb0));
        g.drawText(bars[i].text, valLabel, juce::Justification::centred, false);

        auto meterRect = slot.reduced(8.0f, 1.0f);
        g.setColour(juce::Colour(0xff1c2208));
        g.fillRoundedRectangle(meterRect, 2.0f);
        const float fh = meterRect.getHeight() * juce::jlimit(0.0f, 1.0f, bars[i].val);
        g.setColour(chCol.withAlpha(0.9f));
        g.fillRoundedRectangle(meterRect.getX(), meterRect.getBottom() - fh, meterRect.getWidth(), fh, 2.0f);
    }

    inner.removeFromTop(4.0f);

    // 5. Forma de onda do instrumento e osciloscopio da saida
    auto wavePane = inner;
    g.setColour(kLcdPane);
    g.fillRoundedRectangle(wavePane, 3.0f);
    g.setColour(kLcdLine);
    g.drawRoundedRectangle(wavePane, 3.0f, 1.0f);

    const float midY = wavePane.getCentreY();
    g.setColour(juce::Colour(0xff343c0c));
    g.drawHorizontalLine(static_cast<int>(midY), wavePane.getX() + 2.0f, wavePane.getRight() - 2.0f);

    const auto& wf = voice.getWaveformPreview();
    if (!wf.empty()) {
        juce::Path wavePath;
        const float w = wavePane.getWidth() - 8.0f;
        const float h = wavePane.getHeight() * 0.42f;
        const float startX = wavePane.getX() + 4.0f;
        for (size_t i = 0; i < wf.size(); ++i) {
            const float px = startX + (static_cast<float>(i) / static_cast<float>(wf.size() - 1)) * w;
            const float envAtten = std::exp(-static_cast<float>(i) / (25.0f + voice.getDecay() * 110.0f));
            const float py = midY - wf[i] * envAtten * h;
            if (i == 0) wavePath.startNewSubPath(px, midY);
            wavePath.lineTo(px, py);
        }
        wavePath.lineTo(startX + w, midY);
        g.setColour(chCol.withAlpha(0.22f));
        g.fillPath(wavePath);
        g.setColour(chCol);
        g.strokePath(wavePath, juce::PathStrokeType(1.4f));
    }

    std::array<float, 128> scope {};
    engine.getScopeSnapshot(scope);
    juce::Path scopePath;
    const float sw = wavePane.getWidth() - 8.0f;
    const float sh = wavePane.getHeight() * 0.35f;
    const float sx0 = wavePane.getX() + 4.0f;
    for (size_t i = 0; i < scope.size(); ++i) {
        const float px = sx0 + (static_cast<float>(i) / 127.0f) * sw;
        const float py = midY - juce::jlimit(-1.0f, 1.0f, scope[i]) * sh;
        if (i == 0) scopePath.startNewSubPath(px, py);
        else scopePath.lineTo(px, py);
    }
    g.setColour(juce::Colour(0xffd4f06a).withAlpha(0.65f));
    g.strokePath(scopePath, juce::PathStrokeType(1.1f));

    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.setColour(kLcdTextDim.withAlpha(0.9f));
    g.drawText(tr("WAVEFORM / DROP A WAV HERE", "ONDA / ARRASTE UM WAV PARA AQUI"),
               wavePane.reduced(5.0f, 2.0f), juce::Justification::topRight, true);

    // 6. Janela temporaria de edicao de parametros (1,8 s depois de mexer num potenciometro)
    const juce::uint32 nowMs = juce::Time::getMillisecondCounter();
    if (processor.getPopupTitle().isNotEmpty() && (nowMs - processor.getPopupTimestampMs()) < 1800u) {
        auto popRect = screenRect.withSizeKeepingCentre(250.0f, 46.0f);
        g.setColour(juce::Colour(0xf2101505));
        g.fillRoundedRectangle(popRect, 4.0f);
        g.setColour(juce::Colour(0xff9dff6a));
        g.drawRoundedRectangle(popRect, 4.0f, 1.5f);

        g.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::bold)));
        g.setColour(juce::Colours::white);
        g.drawText(processor.getPopupTitle() + ": " + processor.getPopupValueText(),
                   popRect.reduced(8.0f, 5.0f).removeFromTop(18.0f),
                   juce::Justification::centred, true);

        auto barArea = popRect.reduced(14.0f, 7.0f).removeFromBottom(10.0f);
        g.setColour(kLcdRibbon);
        g.fillRoundedRectangle(barArea, 3.0f);
        g.setColour(juce::Colour(0xff9dff6a));
        g.fillRoundedRectangle(barArea.getX(), barArea.getY(),
                               barArea.getWidth() * processor.getPopupNormValue(), barArea.getHeight(), 3.0f);
    }
}

} // namespace ReplicantTR8S
