// Registro simple a archivo y a OutputDebugString (Windows) / stderr.
#pragma once

#include <string>

namespace rvc
{
    // Define el archivo de log (UTF-8). Si el archivo supera ~2 MB se vacía al abrir.
    void SetLogFile(const std::string& path);
    // También escribir en stderr (útil en pruebas).
    void SetLogToStderr(bool value);
    void Log(const char* format, ...);
}
