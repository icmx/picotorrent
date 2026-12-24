#include "utils.hpp"

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

#include <sstream>

#include <Windows.h>
#include <ShlObj.h>

namespace fs = std::filesystem;

using pt::Utils;

bool Utils::isMagnetLink(std::string const& input)
{
    return input.rfind("magnet:?", 0) == 0;
}

void Utils::openAndSelect(fs::path path)
{
    std::wstringstream ss;
    ss << L"explorer.exe /select,\"" << path.native() << L"\"";
    wxExecute(ss.str());
}

std::string Utils::toStdString(wxString const& input)
{
    int length = static_cast<int>(input.length());
    int size = WideCharToMultiByte(CP_UTF8, 0, input.wc_str(), length, nullptr, 0, nullptr, nullptr);
    std::string result(size, 0);
    WideCharToMultiByte(CP_UTF8, 0, input.wc_str(), length, &result[0], size, nullptr, nullptr);
    return result;
}

std::wstring Utils::toStdWString(std::string const& input)
{
    int size = MultiByteToWideChar(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), nullptr, 0);
    std::wstring result(size, 0);
    MultiByteToWideChar(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), &result[0], size);
    return result;
}
