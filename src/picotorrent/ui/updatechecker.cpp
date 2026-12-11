#include "updatechecker.hpp"

#include <array>
#include <cstdio>
#include <string>

#include <boost/log/trivial.hpp>
#include <fmt/format.h>
#include <fmt/xchar.h>
#include <nlohmann/json.hpp>
#include <wx/weakref.h>

#include <Windows.h>
#include <CommCtrl.h>

#include "../buildinfo.hpp"
#include "../core/configuration.hpp"
#include "../core/utils.hpp"
#include "../http/httpclient.hpp"
#include "translator.hpp"

using json = nlohmann::json;

namespace
{
    // Accepts "x.y.z" only
    bool ParseVersion(std::string const& text, std::array<int, 3>& result)
    {
        char rest = 0;
        return sscanf_s(text.c_str(), "%d.%d.%d%c", &result[0], &result[1], &result[2], &rest, 1) == 3;
    }

    std::string GetString(json const& object, const char* key)
    {
        auto it = object.find(key);
        return it != object.end() && it->is_string() ? it->get<std::string>() : std::string();
    }

    void ShowMessage(wxWindow* parent, std::wstring const& text)
    {
        TASKDIALOGCONFIG tdf = { sizeof(TASKDIALOGCONFIG) };
        tdf.dwCommonButtons = TDCBF_OK_BUTTON;
        tdf.dwFlags = TDF_POSITION_RELATIVE_TO_WINDOW;
        tdf.hwndParent = parent->GetHWND();
        tdf.pszMainIcon = TD_INFORMATION_ICON;
        tdf.pszMainInstruction = text.c_str();
        tdf.pszWindowTitle = L"PicoTorrent";

        TaskDialogIndirect(&tdf, nullptr, nullptr, nullptr);
    }

    void ShowUpdateAvailable(wxWindow* parent, std::shared_ptr<pt::Core::Configuration> const& cfg, std::string const& version, std::string const& url)
    {
        std::wstring main = fmt::format(i18n("update_check.available"), pt::Utils::toStdWString(version));
        std::wstring show = i18n("update_check.show_on_github");
        std::wstring ignore = i18n("update_check.ignore");

        const TASKDIALOG_BUTTON buttons[] =
        {
            { 1000, show.c_str() },
        };

        TASKDIALOGCONFIG tdf = { sizeof(TASKDIALOGCONFIG) };
        tdf.cButtons = ARRAYSIZE(buttons);
        tdf.dwCommonButtons = TDCBF_CLOSE_BUTTON;
        tdf.dwFlags = TDF_POSITION_RELATIVE_TO_WINDOW | TDF_USE_COMMAND_LINKS;
        tdf.hwndParent = parent->GetHWND();
        tdf.pButtons = buttons;
        tdf.pszMainIcon = TD_INFORMATION_ICON;
        tdf.pszMainInstruction = main.c_str();
        tdf.pszVerificationText = ignore.c_str();
        tdf.pszWindowTitle = L"PicoTorrent";

        int button = -1;
        BOOL ignoreChecked = FALSE;

        TaskDialogIndirect(&tdf, &button, nullptr, &ignoreChecked);

        if (button == 1000)
        {
            wxLaunchDefaultBrowser(url);
        }

        if (ignoreChecked)
        {
            cfg->Set("update_checks.ignored_version", version);
        }
    }
}

void pt::UI::CheckForUpdate(wxWindow* parent, std::shared_ptr<Core::Configuration> cfg, bool force)
{
    std::string url = cfg->Get<std::string>("update_checks.url").value_or("");
    wxWeakRef<wxWindow> parentRef(parent);

    auto client = std::make_shared<Http::HttpClient>();
    client->Get(
        url,
        [parentRef, cfg, force](int statusCode, std::string const& body)
        {
            if (!parentRef) { return; }

            if (statusCode != 200)
            {
                BOOST_LOG_TRIVIAL(warning) << "Update check returned status " << statusCode;
            }

            // 0 means no response (network error)
            if (statusCode == 0)
            {
                if (force) { ShowMessage(parentRef, i18n("update_check.check_failed")); }
                return;
            }

            json release = json::parse(body, nullptr, false);

            if (statusCode == 200 && release.is_object())
            {
                std::string version = GetString(release, "tag_name");
                std::string releaseUrl = GetString(release, "html_url");

                if (!version.empty() && version[0] == 'v')
                {
                    version.erase(0, 1);
                }

                std::array<int, 3> latest;
                std::array<int, 3> current;

                if (ParseVersion(version, latest)
                    && ParseVersion(BuildInfo::version(), current)
                    && !releaseUrl.empty())
                {
                    if (!force && version == cfg->Get<std::string>("update_checks.ignored_version").value_or(""))
                    {
                        return;
                    }

                    if (latest > current)
                    {
                        ShowUpdateAvailable(parentRef, cfg, version, releaseUrl);
                        return;
                    }
                }
            }

            // Also reached on 404, which GitHub returns while there are no releases
            if (force)
            {
                ShowMessage(parentRef, i18n("update_check.none_available"));
            }
        });
}
