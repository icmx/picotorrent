#pragma once

#include <filesystem>
#include <string>

namespace pt
{
class Utils
{
public:
    // The parameters of a magnet link can come in any order, so only its start
    // is checked here. libtorrent validates the rest when it parses the link
    static bool isMagnetLink(std::string const& input);
    static void openAndSelect(std::filesystem::path path);
    static std::string toStdString(std::wstring const& input);
    static std::wstring toStdWString(std::string const& input);
};
}
