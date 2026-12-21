// Idioma de la interfaz. Los textos se escriben en inglés en el código (Tr("...")) y se traducen
// con la tabla de Translations.inc. Si falta una traducción se muestra el inglés.
#pragma once

#include <initializer_list>
#include <string>

namespace rvc
{
    enum class Language
    {
        English,
        Chinese,     // chino simplificado
        Hindi,
        Spanish,
        French,
        Arabic,      // de derecha a izquierda
        Portuguese,  // de Brasil
        German,
    };
    constexpr int kLanguageCount = 8;

    void SetLanguage(Language language);
    Language GetLanguage();
    bool IsRightToLeft();

    // Código de dos letras ("en", "zh", ...) y su inversa (acepta también "es-AR", "pt_BR", ...).
    const char* LanguageCode(Language language);
    bool LanguageFromCode(const std::string& code, Language& language);

    // Traducción del texto en inglés al idioma actual (UTF-8).
    const char* Tr(const char* english);
    // Igual, reemplazando {0}, {1}, ... por los argumentos.
    std::string Tr(const char* english, std::initializer_list<std::string> args);

    // Separador decimal del idioma actual ('.' o ',').
    char DecimalSeparator();

    // Para las pruebas: recorre la tabla de traducciones.
    struct TranslationEntry
    {
        const char* english;
        const char* text[kLanguageCount - 1];  // chino, hindi, español, francés, árabe, portugués, alemán
    };
    const TranslationEntry* GetTranslations(int& count);
}
