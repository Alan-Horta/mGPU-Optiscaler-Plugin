// Dónde está el plugin, y rutas como texto para el usuario.
#pragma once

#include <windows.h>

#include <filesystem>
#include <string>

std::string shown(const std::filesystem::path& path);
// La carpeta de un módulo; con nullptr, la del juego.
std::filesystem::path folderOf(HMODULE module);
// <OptiScaler>\custom\mgpu-xefg\ffx_fg: donde está esta DLL.
std::filesystem::path pluginFolder();
