#include "environment.hpp"

#include <Windows.h>
#include <ShlObj.h>
#include <Shlwapi.h>

#pragma warning(push)
#pragma warning(disable : 4244)
#include <boost/log/trivial.hpp>
#include <boost/log/expressions.hpp>
#include <boost/log/attributes/timer.hpp>
#include <boost/log/support/date_time.hpp>
#include <boost/log/utility/setup/file.hpp>
#include <boost/log/utility/setup/common_attributes.hpp>
#pragma warning(pop)

#include "utils.hpp"

namespace fs = std::filesystem;
using pt::Core::Environment;

namespace expr = boost::log::expressions;

Environment::Environment()
    : m_startupTime(std::chrono::system_clock::now())
{
}

std::shared_ptr<Environment> Environment::Create()
{
    std::shared_ptr<Environment> env(new Environment());

    try
    {
        boost::log::add_file_log(
            boost::log::keywords::file_name = Utils::toStdString(env->GetLogFilePath().generic_wstring()),
            boost::log::keywords::auto_flush = true,
            boost::log::keywords::format = expr::stream
                                           << expr::format_date_time<boost::posix_time::ptime>("TimeStamp", "%Y-%m-%d %H:%M:%S.%f") << " "
                                           << "[" << expr::attr<boost::log::attributes::timer::value_type>("Uptime") << "] "
                                           << "[" << expr::attr<boost::log::attributes::current_thread_id::value_type>("ThreadID") << "] "
                                           << boost::log::trivial::severity << ": "
                                           << expr::message);

        boost::log::add_common_attributes();
        boost::log::core::get()->add_global_attribute("Uptime", boost::log::attributes::timer());

        BOOST_LOG_TRIVIAL(info) << "PicoTorrent starting up...";
    }
    catch (std::exception const&)
    {
        // The log file is the first thing that is written
        boost::log::core::get()->remove_all_sinks();

        fs::path dataPath = env->GetApplicationDataPath();
        std::string message = "PicoTorrent cannot write to its folder:\n" + Utils::toStdString(dataPath.wstring());

        if (dataPath == env->GetApplicationPath())
        {
            message += "\n\nThe portable version keeps its settings next to PicoTorrent.exe. "
                       "Move it to another folder, or use the installer.";
        }

        throw std::runtime_error(message);
    }

    return env;
}

fs::path Environment::GetApplicationDataPath()
{
    if (IsInstalled() || IsAppContainerProcess())
    {
        return fs::path(GetKnownFolderPath(KnownFolder::LocalAppData)) / "PicoTorrent";
    }

    return GetApplicationPath();
}

fs::path Environment::GetApplicationPath()
{
    TCHAR path[MAX_PATH];
    GetModuleFileName(nullptr, path, ARRAYSIZE(path));
    PathRemoveFileSpec(path);

    return path;
}

std::string Environment::GetCurrentLocale()
{
    TCHAR loc[512];
    int res = GetUserDefaultLocaleName(loc, 512);

    if (res == 0)
    {
        BOOST_LOG_TRIVIAL(error) << "Failed to get current locale - defaulting to 'en'";
        return "en";
    }

    // res counts the terminating null
    return Utils::toStdString(
        std::wstring(loc, res - 1));
}

fs::path Environment::GetDatabaseFilePath()
{
    return GetApplicationDataPath() / "PicoTorrent.sqlite";
}

fs::path Environment::GetKnownFolderPath(Environment::KnownFolder knownFolder)
{
    KNOWNFOLDERID fid = {0};

    switch (knownFolder)
    {
    case KnownFolder::LocalAppData:
        fid = FOLDERID_LocalAppData;
        break;

    case KnownFolder::UserDownloads:
        fid = FOLDERID_Downloads;
        break;

    default:
        BOOST_LOG_TRIVIAL(fatal) << "Unknown KnownFolder specified: " << static_cast<int>(knownFolder);
        throw std::runtime_error("Unknown folder");
    }

    PWSTR result;
    HRESULT hr = SHGetKnownFolderPath(fid, 0, nullptr, &result);

    if (SUCCEEDED(hr))
    {
        fs::path p(result);
        CoTaskMemFree(result);
        return p;
    }

    BOOST_LOG_TRIVIAL(fatal) << "Failed to get KnownFolder: " << static_cast<int>(knownFolder);

    throw std::runtime_error("Could not get known folder path");
}

fs::path Environment::GetLogFilePath()
{
    std::time_t tim = std::chrono::system_clock::to_time_t(m_startupTime);
    tm t;
    localtime_s(&t, &tim);

    char frmt[100] = {0};
    snprintf(frmt,
             ARRAYSIZE(frmt),
             "PicoTorrent.%d%02d%02d%02d%02d%02d.log",
             t.tm_year + 1900,
             t.tm_mon + 1,
             t.tm_mday,
             t.tm_hour,
             t.tm_min,
             t.tm_sec);

    return GetApplicationDataPath() / "logs" / frmt;
}

bool Environment::IsAppContainerProcess()
{
    TCHAR path[MAX_PATH];
    GetModuleFileName(nullptr, path, ARRAYSIZE(path));
    PathRemoveFileSpec(path);
    PathCombine(path, path, TEXT("appx.dummy"));
    DWORD dwAttr = GetFileAttributes(path);

    return (dwAttr != INVALID_FILE_ATTRIBUTES && !(dwAttr & FILE_ATTRIBUTE_DIRECTORY));
}

bool Environment::IsInstalled()
{
    HKEY hKey = nullptr;

    LSTATUS lStatus = RegOpenKeyEx(
        HKEY_LOCAL_MACHINE,
        TEXT("Software\\PicoTorrent"),
        0,
        KEY_READ,
        &hKey);

    if (lStatus != ERROR_SUCCESS)
    {
        if (hKey != nullptr)
        {
            RegCloseKey(hKey);
        }
        return false;
    }

    TCHAR installDirectory[MAX_PATH];
    // Size is in bytes; keep room for a terminator the value may lack
    DWORD bufSize = sizeof(installDirectory) - sizeof(TCHAR);

    lStatus = RegQueryValueEx(
        hKey,
        L"InstallDirectory",
        nullptr,
        nullptr,
        reinterpret_cast<LPBYTE>(installDirectory),
        &bufSize);

    if (lStatus != ERROR_SUCCESS)
    {
        if (hKey != nullptr)
        {
            RegCloseKey(hKey);
        }
        return false;
    }

    installDirectory[bufSize / sizeof(TCHAR)] = TEXT('\0');

    TCHAR currentLocation[MAX_PATH];
    GetModuleFileName(nullptr, currentLocation, ARRAYSIZE(currentLocation));

    TCHAR installedFile[MAX_PATH];
    PathCombine(installedFile, installDirectory, TEXT("PicoTorrent.exe"));

    // The current location has the letter case the program was started with
    if (CompareStringOrdinal(currentLocation, -1, installedFile, -1, TRUE) == CSTR_EQUAL)
    {
        if (hKey != nullptr)
        {
            RegCloseKey(hKey);
        }
        return true;
    }

    if (hKey != nullptr)
    {
        RegCloseKey(hKey);
    }

    return false;
}
