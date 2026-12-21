#include "Lang.h"

#include <cctype>
#include <cstring>
#include <iterator>
#include <string_view>
#include <unordered_map>

namespace rvc
{
    namespace
    {
        // Orden de las columnas: chino, hindi, español, francés, árabe, portugués, alemán.
        const TranslationEntry kTranslations[] = {
#include "Translations.inc"
        };

        Language g_language = Language::English;

        const std::unordered_map<std::string_view, const TranslationEntry*>& Index()
        {
            static const auto index = [] {
                std::unordered_map<std::string_view, const TranslationEntry*> m;
                for (const auto& e : kTranslations)
                    m.emplace(e.english, &e);
                return m;
            }();
            return index;
        }

        const char* kCodes[kLanguageCount] = { "en", "zh", "hi", "es", "fr", "ar", "pt", "de" };
    }

    void SetLanguage(Language language)
    {
        g_language = language;
    }

    Language GetLanguage()
    {
        return g_language;
    }

    bool IsRightToLeft()
    {
        return g_language == Language::Arabic;
    }

    const char* LanguageCode(Language language)
    {
        int i = (int)language;
        return i >= 0 && i < kLanguageCount ? kCodes[i] : "en";
    }

    bool LanguageFromCode(const std::string& code, Language& language)
    {
        if (code.size() < 2)
            return false;
        char lc[3] = { (char)std::tolower((unsigned char)code[0]), (char)std::tolower((unsigned char)code[1]), 0 };
        for (int i = 0; i < kLanguageCount; i++)
        {
            if (std::strcmp(lc, kCodes[i]) == 0)
            {
                language = (Language)i;
                return true;
            }
        }
        return false;
    }

    const char* Tr(const char* english)
    {
        if (g_language == Language::English || !english)
            return english;
        auto it = Index().find(english);
        if (it == Index().end())
            return english;
        const char* t = it->second->text[(int)g_language - 1];
        return t && *t ? t : english;
    }

    std::string Tr(const char* english, std::initializer_list<std::string> args)
    {
        std::string out = Tr(english);
        int i = 0;
        for (const auto& a : args)
        {
            std::string key = "{" + std::to_string(i++) + "}";
            for (size_t pos = out.find(key); pos != std::string::npos; pos = out.find(key, pos + a.size()))
                out.replace(pos, key.size(), a);
        }
        return out;
    }

    char DecimalSeparator()
    {
        switch (g_language)
        {
        case Language::Spanish:
        case Language::French:
        case Language::Portuguese:
        case Language::German:
            return ',';
        default:
            return '.';
        }
    }

    const TranslationEntry* GetTranslations(int& count)
    {
        count = (int)std::size(kTranslations);
        return kTranslations;
    }
}
