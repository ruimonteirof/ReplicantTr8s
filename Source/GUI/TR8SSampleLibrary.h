#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "TR8SUiSettings.h"
#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>

namespace ReplicantTR8S {

using UiSettings::tr;

// ----------------------------------------------------------------------------
// Biblioteca de amostras do utilizador, apresentada como painel dentro do plugin.
// Percorre uma pasta (e subpastas) em segundo plano, filtra por texto e carrega a amostra
// escolhida no instrumento selecionado. Aceita tambem uma pasta largada em cima da janela e
// permite abrir um ficheiro directamente (o seletor de pastas do Windows nao mostra ficheiros).
// ----------------------------------------------------------------------------
class SampleLibraryPanel : public juce::Component,
                           private juce::ListBoxModel,
                           private juce::TextEditor::Listener {
public:
    SampleLibraryPanel(std::function<void(const juce::File&)> pickCallback, std::function<void()> closeCallback)
        : onPick(std::move(pickCallback)), onClose(std::move(closeCallback))
    {
        searchBox.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff0a0f14));
        searchBox.setColour(juce::TextEditor::textColourId, juce::Colour(0xffe8f1f8));
        searchBox.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff2a3745));
        searchBox.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xff38ff9c));
        searchBox.setFont(juce::Font(juce::FontOptions(15.0f)));
        searchBox.setJustification(juce::Justification::centredLeft);
        searchBox.setIndents(10, 0);
        searchBox.addListener(this);
        addAndMakeVisible(searchBox);

        auto styleBtn = [this](juce::TextButton& b, juce::uint32 bg, juce::uint32 fg) {
            b.setColour(juce::TextButton::buttonColourId, juce::Colour(bg));
            b.setColour(juce::TextButton::textColourOffId, juce::Colour(fg));
            addAndMakeVisible(b);
        };
        styleBtn(chooseFolderBtn, 0xff17313a, 0xff7ff7ff);
        styleBtn(upBtn, 0xff1b2530, 0xffb9c8d6);
        styleBtn(openFileBtn, 0xff3a2a10, 0xffffc83b);
        styleBtn(closeBtn, 0xff2e1820, 0xffff8a9a);
        chooseFolderBtn.onClick = [this] { chooseFolder(); };
        upBtn.onClick = [this] {
            const auto parent = folder.getParentDirectory();
            if (folder.isDirectory() && parent != folder)
                setFolder(parent, true);
        };
        openFileBtn.onClick = [this] { chooseFile(); };
        closeBtn.onClick = [this] { close(); };

        list.setModel(this);
        list.setRowHeight(38);
        list.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        list.setColour(juce::ListBox::outlineColourId, juce::Colour(0xff2a3745));
        list.setOutlineThickness(1);
        addAndMakeVisible(list);

        setWantsKeyboardFocus(true);
        applyLanguage();
        setVisible(false);
    }

    ~SampleLibraryPanel() override {
        if (cancelFlag != nullptr)
            cancelFlag->store(true);
    }

    void applyLanguage() {
        searchBox.setTextToShowWhenEmpty(tr("Search: kick, clap, hat, 909...", "Pesquisar: kick, clap, hat, 909..."),
                                         juce::Colour(0xff6f7f8e));
        chooseFolderBtn.setButtonText(tr("CHOOSE FOLDER", "ESCOLHER PASTA"));
        upBtn.setButtonText(tr("PARENT FOLDER", "PASTA ACIMA"));
        openFileBtn.setButtonText(tr("OPEN FILE...", "ABRIR FICHEIRO..."));
        closeBtn.setButtonText(tr("CLOSE", "FECHAR"));
        chooseFolderBtn.setTooltip(tr("Pick the folder where you extracted your samples; subfolders are included",
                                      "Escolha a pasta onde extraiu as amostras; as subpastas s\303\243o inclu\303\255das"));
        upBtn.setTooltip(tr("Go up one level and scan again", "Subir um n\303\255vel e ler de novo"));
        openFileBtn.setTooltip(tr("Pick one audio file; its folder becomes the library",
                                  "Escolher um ficheiro de \303\241udio; a pasta dele passa a ser a biblioteca"));
        repaint();
    }

    // Mostra o painel para o instrumento indicado; reutiliza a ultima pasta guardada
    void openFor(const juce::String& targetName, juce::Colour targetColour) {
        target = targetName;
        targetCol = targetColour;
        const juce::File saved(UiSettings::get("sampleLibDir", ""));
        setVisible(true);
        toFront(false);
        if (saved.isDirectory() && saved != folder)
            setFolder(saved, false);
        else if (!saved.isDirectory() && folder == juce::File())
            applyFilter();
        grabKeyboardFocus();
        searchBox.grabKeyboardFocus();
    }

    void setTarget(const juce::String& targetName, juce::Colour targetColour) {
        if (target != targetName || targetCol != targetColour) {
            target = targetName;
            targetCol = targetColour;
            repaint();
        }
    }

    void setFolder(const juce::File& f, bool persist) {
        if (!f.isDirectory())
            return;
        folder = f;
        if (persist)
            UiSettings::set("sampleLibDir", f.getFullPathName());
        searchBox.setText({}, juce::dontSendNotification);
        startScan();
        resized();
        repaint();
    }

    void close() {
        setVisible(false);
        if (onClose)
            onClose();
    }

    // ---- Component ----
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xd0050709));

        const auto card = cardBounds().toFloat();
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.fillRoundedRectangle(card.translated(0.0f, 6.0f).expanded(2.0f), 18.0f);
        juce::ColourGradient cg(juce::Colour(0xff151c24), card.getX(), card.getY(),
                                juce::Colour(0xff0e1319), card.getX(), card.getBottom(), false);
        g.setGradientFill(cg);
        g.fillRoundedRectangle(card, 16.0f);
        g.setColour(juce::Colour(0xff2c3a48));
        g.drawRoundedRectangle(card, 16.0f, 1.2f);

        auto inner = card.reduced(22.0f, 18.0f);
        auto head = inner.removeFromTop(34.0f);
        g.setFont(juce::Font(juce::FontOptions(20.0f, juce::Font::bold)));
        g.setColour(juce::Colours::white);
        g.drawText(tr("SAMPLE LIBRARY", "BIBLIOTECA DE AMOSTRAS"), head.removeFromLeft(330.0f),
                   juce::Justification::centredLeft, false);

        // Etiqueta do instrumento de destino
        {
            const auto label = tr("LOADS ONTO  ", "CARREGA EM  ") + target;
            g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
            const int w = juce::jmin(static_cast<int>(head.getWidth()) - 90, 330);
            auto chip = head.removeFromLeft(static_cast<float>(w)).reduced(0.0f, 4.0f);
            g.setColour(targetCol.withAlpha(0.18f));
            g.fillRoundedRectangle(chip, chip.getHeight() * 0.5f);
            g.setColour(targetCol);
            g.drawRoundedRectangle(chip, chip.getHeight() * 0.5f, 1.2f);
            g.drawText(label, chip.reduced(12.0f, 0.0f), juce::Justification::centredLeft, true);
        }

        // Caminho da pasta
        auto pathRow = pathBounds().toFloat();
        g.setFont(juce::Font(juce::FontOptions(12.5f)));
        g.setColour(juce::Colour(0xff8d99a6));
        g.drawText(folder.isDirectory() ? folder.getFullPathName() : tr("No folder chosen yet", "Ainda n\303\243o escolheu nenhuma pasta"),
                   pathRow, juce::Justification::centredLeft, true);

        // Rodape
        g.setFont(juce::Font(juce::FontOptions(12.5f)));
        g.setColour(juce::Colour(0xff9fb0bf));
        juce::String status;
        if (scanning)
            status = tr("Scanning folder...", "A ler a pasta...");
        else if (folder.isDirectory())
            status = juce::String(visible.size()) + " / " + juce::String(allFiles.size()) + tr(" files", " ficheiros")
                     + "   |   " + tr("Click a file to load it and hear it. Up and down arrows browse, Esc closes.",
                                      "Clique num ficheiro para o carregar e ouvir. Setas cima e baixo percorrem, Esc fecha.");
        else
            status = tr("Drop a folder anywhere on this window, or use the buttons above.",
                        "Largue uma pasta em qualquer ponto desta janela, ou use os bot\303\265es acima.");
        g.drawFittedText(status, footerBounds(), juce::Justification::centredLeft, 2, 1.0f);

        // Fundo da lista (a lista e transparente para deixar ver as mensagens por baixo)
        g.setColour(juce::Colour(0xff0a0f14));
        g.fillRect(list.getBounds());

        // Mensagens quando a lista esta vazia
        if (visible.isEmpty() && !scanning) {
            auto msg = list.getBounds().toFloat().reduced(36.0f, 24.0f);
            g.setColour(juce::Colour(0xffc4d0db));
            g.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
            juce::String head1, body;
            if (!folder.isDirectory()) {
                head1 = tr("Choose the folder with your samples", "Escolha a pasta com as suas amostras");
                body = tr("Extract the sample pack first (a ZIP cannot be read directly). Then press CHOOSE FOLDER, enter the "
                          "folder and press Select folder. Note that the Windows folder picker never lists files, so the folder "
                          "looks empty; that is normal. Subfolders are included.\n\n"
                          "Shortcut: press OPEN FILE and pick any WAV; its folder becomes the library.",
                          "Extraia primeiro o pacote de amostras (um ZIP n\303\243o pode ser lido diretamente). Depois carregue em "
                          "ESCOLHER PASTA, entre na pasta e carregue em Selecionar pasta. O seletor de pastas do Windows nunca "
                          "mostra ficheiros, por isso a pasta parece vazia; \303\251 normal. As subpastas s\303\243o inclu\303\255das.\n\n"
                          "Atalho: carregue em ABRIR FICHEIRO e escolha um WAV qualquer; a pasta dele passa a ser a biblioteca.");
            } else if (allFiles.isEmpty()) {
                head1 = tr("No audio files found here", "N\303\243o foram encontrados ficheiros de \303\241udio aqui");
                body = tr("This folder and its subfolders hold no WAV, AIFF, FLAC, MP3 or OGG files. If the pack is still "
                          "a ZIP, extract it first. You can also try PARENT FOLDER or CHOOSE FOLDER.",
                          "Esta pasta e as subpastas n\303\243o t\303\252m ficheiros WAV, AIFF, FLAC, MP3 ou OGG. Se o pacote ainda "
                          "estiver em ZIP, extraia-o primeiro. Pode tamb\303\251m tentar PASTA ACIMA ou ESCOLHER PASTA.");
            } else {
                head1 = tr("Nothing matches your search", "Nada corresponde \303\240 pesquisa");
            }
            g.drawText(head1, msg.removeFromTop(26.0f), juce::Justification::centred, false);
            if (body.isNotEmpty()) {
                g.setFont(juce::Font(juce::FontOptions(13.5f)));
                g.setColour(juce::Colour(0xff93a2b0));
                g.drawFittedText(body, msg.toNearestInt(), juce::Justification::centredTop, 9, 1.0f);
            }
        }
    }

    void resized() override {
        const auto card = cardBounds();
        auto inner = card.reduced(22, 18);
        inner.removeFromTop(34);
        inner.removeFromTop(6);

        auto row1 = inner.removeFromTop(30);
        pathRect = row1;
        inner.removeFromTop(8);

        auto row2 = inner.removeFromTop(34);
        closeBtn.setBounds(row2.removeFromRight(86));
        row2.removeFromRight(8);
        openFileBtn.setBounds(row2.removeFromRight(150));
        row2.removeFromRight(8);
        upBtn.setBounds(row2.removeFromRight(140));
        row2.removeFromRight(8);
        chooseFolderBtn.setBounds(row2.removeFromRight(150));
        row2.removeFromRight(12);
        searchBox.setBounds(row2);

        inner.removeFromTop(10);
        footerRect = inner.removeFromBottom(38);
        inner.removeFromBottom(6);
        list.setBounds(inner);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (!cardBounds().contains(e.getPosition()))
            close();
    }

    bool keyPressed(const juce::KeyPress& key) override {
        if (key == juce::KeyPress::escapeKey) {
            close();
            return true;
        }
        return false;
    }

private:
    juce::Rectangle<int> cardBounds() const {
        const int w = juce::jmin(getWidth() - 80, 900);
        const int h = juce::jmin(getHeight() - 60, 700);
        return juce::Rectangle<int>(0, 0, juce::jmax(300, w), juce::jmax(300, h)).withCentre(getLocalBounds().getCentre());
    }
    juce::Rectangle<int> pathBounds() const { return pathRect; }
    juce::Rectangle<int> footerBounds() const { return footerRect; }

    juce::File startDirectory() const {
        if (folder.isDirectory())
            return folder;
        const auto downloads = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads");
        if (downloads.isDirectory())
            return downloads;
        return juce::File::getSpecialLocation(juce::File::userMusicDirectory);
    }

    void chooseFolder() {
        chooser = std::make_unique<juce::FileChooser>(
            tr("Choose the folder with your samples (subfolders are included)",
               "Escolha a pasta com as suas amostras (as subpastas s\303\243o inclu\303\255das)"),
            startDirectory());
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                             [safe = juce::Component::SafePointer<SampleLibraryPanel>(this)](const juce::FileChooser& fc) {
            if (safe == nullptr)
                return;
            const auto r = fc.getResult();
            if (r.isDirectory())
                safe->setFolder(r, true);
        });
    }

    void chooseFile() {
        chooser = std::make_unique<juce::FileChooser>(
            tr("Choose an audio file (its folder becomes the library)",
               "Escolha um ficheiro de \303\241udio (a pasta dele passa a ser a biblioteca)"),
            startDirectory(), "*.wav;*.aiff;*.aif;*.flac;*.mp3;*.ogg");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                             [safe = juce::Component::SafePointer<SampleLibraryPanel>(this)](const juce::FileChooser& fc) {
            if (safe == nullptr)
                return;
            const auto r = fc.getResult();
            if (!r.existsAsFile())
                return;
            safe->setFolder(r.getParentDirectory(), true);
            if (safe->onPick)
                safe->onPick(r);
        });
    }

    void startScan() {
        if (cancelFlag != nullptr)
            cancelFlag->store(true);
        cancelFlag = std::make_shared<std::atomic<bool>>(false);
        scanning = true;
        allFiles.clear();
        names.clear();
        subs.clear();
        applyFilter();

        auto flag = cancelFlag;
        const juce::File root = folder;
        juce::Component::SafePointer<SampleLibraryPanel> safe(this);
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
        subs.clear();
        for (const auto& f : allFiles) {
            names.add(f.getFileNameWithoutExtension());
            subs.add(f.getParentDirectory().getRelativePathFrom(folder).replaceCharacter('\\', '/'));
        }
        scanning = false;
        applyFilter();
    }

    // ---- ListBoxModel ----
    int getNumRows() override { return visible.size(); }

    void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) override {
        if (!juce::isPositiveAndBelow(row, visible.size()))
            return;
        const int idx = visible[row];
        if (selected)
            g.fillAll(juce::Colour(0xff1b4a5c));
        else if (row % 2 == 1)
            g.fillAll(juce::Colour(0x0affffff));

        g.setColour(selected ? juce::Colour(0xff38ff9c) : juce::Colour(0xff3b4a58));
        g.fillRoundedRectangle(10.0f, static_cast<float>(h) * 0.5f - 4.0f, 8.0f, 8.0f, 4.0f);

        g.setColour(selected ? juce::Colours::white : juce::Colour(0xffe2ebf3));
        g.setFont(juce::Font(juce::FontOptions(14.5f, juce::Font::bold)));
        g.drawText(names[idx], 28, 2, w - 36, h / 2 + 2, juce::Justification::bottomLeft, true);

        const auto sub = subs[idx];
        g.setColour(selected ? juce::Colour(0xffbfe9f6) : juce::Colour(0xff77879a));
        g.setFont(juce::Font(juce::FontOptions(11.5f)));
        g.drawText(sub.isEmpty() || sub == "." ? juce::String("/") : sub, 28, h / 2 + 5, w - 36, h / 2 - 6,
                   juce::Justification::topLeft, true);
    }

    void selectedRowsChanged(int lastRowSelected) override {
        if (!juce::isPositiveAndBelow(lastRowSelected, visible.size()))
            return;
        if (onPick)
            onPick(allFiles[visible[lastRowSelected]]);
    }

    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override {
        if (juce::isPositiveAndBelow(row, visible.size()) && onPick)
            onPick(allFiles[visible[row]]);
    }

    void returnKeyPressed(int) override { close(); }

    // ---- TextEditor::Listener ----
    void textEditorTextChanged(juce::TextEditor&) override { applyFilter(); }

    void textEditorReturnKeyPressed(juce::TextEditor&) override {
        if (visible.size() > 0 && list.getSelectedRow() < 0)
            list.selectRow(0);
        list.grabKeyboardFocus();
    }

    void textEditorEscapeKeyPressed(juce::TextEditor&) override { close(); }

    void applyFilter() {
        const auto tokens = juce::StringArray::fromTokens(searchBox.getText().trim(), " ", "");
        visible.clear();
        for (int i = 0; i < names.size(); ++i) {
            bool ok = true;
            for (const auto& t : tokens)
                if (t.isNotEmpty() && !(names[i].containsIgnoreCase(t) || subs[i].containsIgnoreCase(t))) { ok = false; break; }
            if (ok)
                visible.add(i);
        }
        list.deselectAllRows();
        list.updateContent();
        list.repaint();
        repaint();
    }

    std::function<void(const juce::File&)> onPick;
    std::function<void()> onClose;

    juce::File folder;
    juce::String target;
    juce::Colour targetCol { 0xff38ff9c };

    juce::Array<juce::File> allFiles;
    juce::StringArray names;
    juce::StringArray subs;
    juce::Array<int> visible;
    bool scanning = false;
    std::shared_ptr<std::atomic<bool>> cancelFlag;

    juce::Rectangle<int> pathRect, footerRect;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::TextEditor searchBox;
    juce::TextButton chooseFolderBtn, upBtn, openFileBtn, closeBtn;
    juce::ListBox list { "samplelib", nullptr };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SampleLibraryPanel)
};

} // namespace ReplicantTR8S
