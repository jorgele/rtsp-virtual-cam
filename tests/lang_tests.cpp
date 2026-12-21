// Pruebas del módulo de idiomas.
#include "../common/CameraSettings.h"
#include "../common/Lang.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace
{
    int g_failures = 0;

    void Check(const char* name, bool ok)
    {
        std::printf("%s %s\n", ok ? "ok   " : "FALLA", name);
        if (!ok)
            g_failures++;
    }
}

int main()
{
    using rvc::Language;

    rvc::SetLanguage(Language::English);
    Check("inglés sin cambios", std::strcmp(rvc::Tr("Save"), "Save") == 0);

    rvc::SetLanguage(Language::Spanish);
    Check("español", std::strcmp(rvc::Tr("Save"), "Guardar") == 0);
    Check("con argumentos", rvc::Tr("IP camera {0}", { "3" }) == "Cámara IP 3");
    Check("texto desconocido queda en inglés", std::strcmp(rvc::Tr("Unknown text"), "Unknown text") == 0);
    Check("separador decimal", rvc::DecimalSeparator() == ',');
    rvc::CameraSettings unnamed;
    unnamed.name = "";
    Check("validación traducida", rvc::Validate(unnamed) == "Falta el nombre de la cámara.");

    rvc::SetLanguage(Language::Arabic);
    Check("árabe de derecha a izquierda", rvc::IsRightToLeft());

    Language l = Language::English;
    Check("código con región", rvc::LanguageFromCode("pt-BR", l) && l == Language::Portuguese);
    Check("código desconocido", !rvc::LanguageFromCode("xx", l));

    int count = 0;
    const rvc::TranslationEntry* table = rvc::GetTranslations(count);
    bool complete = count > 100;
    for (int i = 0; i < count; i++)
        for (const char* t : table[i].text)
            complete = complete && t && *t;
    Check("tabla completa", complete);

    // notas de todas las marcas traducidas
    bool brands = true;
    for (int lang = 1; lang < rvc::kLanguageCount; lang++)
    {
        rvc::SetLanguage((Language)lang);
        for (const auto& b : rvc::GetBrandTemplates())
            brands = brands && std::strcmp(rvc::Tr(b.notes), b.notes) != 0;
    }
    Check("notas de las marcas", brands);

    std::printf(g_failures ? "FALLAS: %d\n" : "Todo OK\n", g_failures);
    return g_failures ? 1 : 0;
}
