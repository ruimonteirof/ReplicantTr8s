#pragma once

#include <juce_core/juce_core.h>

// Definicoes persistentes da interface (idioma, tamanho da janela, favoritos).
// Guardadas num ficheiro de texto simples na pasta de dados da aplicacao do utilizador,
// ao lado do ficheiro que memoriza a localizacao do firmware.
namespace ReplicantTR8S::UiSettings {

inline juce::File settingsFile() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("ReplicantTr8s")
        .getChildFile("ui_settings.ini");
}

inline juce::StringPairArray& store() {
    static juce::StringPairArray data = [] {
        juce::StringPairArray a;
        auto f = settingsFile();
        if (f.existsAsFile()) {
            for (const auto& line : juce::StringArray::fromLines(f.loadFileAsString())) {
                const int eq = line.indexOfChar('=');
                if (eq > 0)
                    a.set(line.substring(0, eq).trim(), line.substring(eq + 1).trim());
            }
        }
        return a;
    }();
    return data;
}

inline void save() {
    auto f = settingsFile();
    f.getParentDirectory().createDirectory();
    juce::String text;
    const auto& s = store();
    for (const auto& k : s.getAllKeys())
        text << k << "=" << s[k] << "\n";
    f.replaceWithText(text);
}

inline juce::String get(const juce::String& key, const juce::String& fallback = {}) {
    const auto& s = store();
    return s.containsKey(key) ? s[key] : fallback;
}

inline void set(const juce::String& key, const juce::String& value) {
    store().set(key, value);
    save();
}

inline bool isPortuguese() { return get("lang", "pt") == "pt"; }
inline void setPortuguese(bool pt) { set("lang", pt ? "pt" : "en"); }

// Devolve o texto no idioma ativo. Os textos estao em UTF-8.
inline juce::String tr(const char* english, const char* portuguese) {
    return juce::String::fromUTF8(isPortuguese() ? portuguese : english);
}

// Favoritos (lista de indices) guardados por catalogo ("kits", "patterns").
inline juce::Array<int> loadFavourites(const juce::String& catalogKey) {
    juce::Array<int> result;
    for (const auto& token : juce::StringArray::fromTokens(get("fav_" + catalogKey), ",", ""))
        if (token.trim().isNotEmpty())
            result.addIfNotAlreadyThere(token.trim().getIntValue());
    return result;
}

inline void saveFavourites(const juce::String& catalogKey, const juce::Array<int>& favourites) {
    juce::StringArray tokens;
    for (int v : favourites)
        tokens.add(juce::String(v));
    set("fav_" + catalogKey, tokens.joinIntoString(","));
}

} // namespace ReplicantTR8S::UiSettings
