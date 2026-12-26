#include "application.hpp"

#include <chrono>
#include <thread>

#include <boost/log/trivial.hpp>
#include <nlohmann/json.hpp>
#include <wx/cmdline.h>
#include <wx/ipc.h>
#include <wx/persist.h>
#include <wx/snglinst.h>
#include <wx/taskbarbutton.h>

#include "persistencemanager.hpp"
#include "core/configuration.hpp"
#include "core/database.hpp"
#include "core/environment.hpp"
#include "core/utils.hpp"
#include "ui/mainframe.hpp"
#include "ui/translator.hpp"

using json = nlohmann::json;
using pt::Application;

static constexpr std::chrono::milliseconds HAND_OVER_INTERVAL(250);
static constexpr std::chrono::seconds HAND_OVER_TIMEOUT(30);

Application::Application()
    : wxApp()
{
}

Application::~Application()
{
}

bool Application::OnCmdLineParsed(wxCmdLineParser& parser)
{
    long waitForPid = -1;
    wxString save_path = L"";

    if (parser.Found(L"wait-for-pid", &waitForPid))
    {
        m_options.pid = waitForPid;
    }

    m_options.silent = parser.Found(L"silent");

    if (parser.Found(L"save-path", &save_path))
    {
        m_options.save_path = Utils::toStdString(save_path);
    }

    for (size_t i = 0; i < parser.GetParamCount(); i++)
    {
        std::wstring param = parser.GetParam(i).ToStdWstring();
        std::string arg = Utils::toStdString(param);

        if (Utils::isMagnetLink(arg))
        {
            m_options.magnets.push_back(arg);
        }
        else
        {
            m_options.files.push_back(Utils::toStdString(std::filesystem::absolute(param).wstring()));
        }
    }

    return true;
}

bool Application::OnExceptionInMainLoop()
{
    // The default handler asks in a message box whose own loop keeps
    // handling events, so an error in a timer stacks box after box.
    // Report the first error once and close; log the rest meanwhile.
    static bool closing = false;

    std::string what = "unknown exception";

    try
    {
        throw;
    }
    catch (std::exception const& e)
    {
        what = e.what();
    }
    catch (...)
    {
    }

    BOOST_LOG_TRIVIAL(fatal) << "Unhandled exception: " << what;

    if (closing)
    {
        return true;
    }

    closing = true;

    wxSafeShowMessage(
        L"PicoTorrent",
        wxString::Format(L"PicoTorrent ran into an error and will close.\n\n%s", Utils::toStdWString(what)));

    // Exit the main loop normally, so torrents and settings are saved
    return false;
}

bool Application::OnInit()
{
    if (!wxApp::OnInit())
    {
        return false;
    }

    if (m_options.pid > 0)
    {
        WaitForPreviousInstance(m_options.pid);
    }

    if (!BecomeMainInstance())
    {
        return false;
    }

    std::shared_ptr<pt::Core::Environment> env;

    try
    {
        env = pt::Core::Environment::Create();
    }
    catch (std::exception const& e)
    {
        wxMessageBox(Utils::toStdWString(e.what()), L"PicoTorrent", wxICON_ERROR);
        return false;
    }

    auto db = std::make_shared<pt::Core::Database>(env);

    if (!db->Migrate())
    {
        wxMessageBox(
            L"Failed to run database migrations. Please check log file.",
            L"PicoTorrent",
            wxICON_ERROR);
        return false;
    }

    auto cfg = std::make_shared<pt::Core::Configuration>(db);

    // Load current locale
    pt::UI::Translator& translator = pt::UI::Translator::GetInstance();
    translator.LoadEmbedded(GetModuleHandle(nullptr));
    translator.SetLocale(
        cfg->Get<std::string>("locale_name")
            .value_or(env->GetCurrentLocale()));

    // Load theme
    if (cfg->IsDarkMode())
    {
        wxApp::MSWEnableDarkMode();
    }

    // Set up persistence manager
    m_persistence = std::make_unique<PersistenceManager>(db);
    wxPersistenceManager::Set(*m_persistence);

    auto mainFrame = new UI::MainFrame(env, db, cfg, m_options);

    auto windowState = static_cast<pt::Core::Configuration::WindowState>(cfg->Get<int>("start_position").value());

    switch (windowState)
    {
    case pt::Core::Configuration::WindowState::Hidden:
        // Only valid if we have a notify icon
        if (cfg->Get<bool>("show_in_notification_area").value())
        {
            mainFrame->MSWGetTaskBarButton()->Hide();
        }
        else
        {
            mainFrame->Show(true);
        }

        break;

    case pt::Core::Configuration::WindowState::Maximized:
        mainFrame->Show(true);
        mainFrame->Maximize();
        break;

    case pt::Core::Configuration::WindowState::Minimized:
        mainFrame->Iconize();
        mainFrame->Show(true);
        break;

    case pt::Core::Configuration::WindowState::Normal:
        mainFrame->Show(true);
        break;
    }

    mainFrame->HandleParams(m_options);

    return true;
}

void Application::OnInitCmdLine(wxCmdLineParser& parser)
{
    static const wxCmdLineEntryDesc cmdLineDesc[] =
        {
            {wxCMD_LINE_OPTION, nullptr, "wait-for-pid", nullptr, wxCMD_LINE_VAL_NUMBER, wxCMD_LINE_PARAM_OPTIONAL},
            {wxCMD_LINE_SWITCH, nullptr, "silent", nullptr, wxCMD_LINE_VAL_NONE, wxCMD_LINE_PARAM_OPTIONAL},
            {wxCMD_LINE_OPTION, nullptr, "save-path", nullptr, wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL},
            {wxCMD_LINE_PARAM, nullptr, nullptr, "params", wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_PARAM_MULTIPLE},
            {wxCMD_LINE_NONE}};

    parser.SetDesc(cmdLineDesc);
    parser.SetSwitchChars(L"-");
}

bool Application::BecomeMainInstance()
{
    auto deadline = std::chrono::steady_clock::now() + HAND_OVER_TIMEOUT;

    while (true)
    {
        m_singleInstance = std::make_unique<wxSingleInstanceChecker>(L"584c8e47-d8a5-4e52-9165-c0650a85723a");

        if (!m_singleInstance->IsAnotherRunning())
        {
            return true;
        }

        // Waiting copies must not hold the mutex, or none of them can
        // take over when the main instance exits
        m_singleInstance.reset();

        if (ActivateOtherInstance())
        {
            return false;
        }

        if (std::chrono::steady_clock::now() >= deadline)
        {
            BOOST_LOG_TRIVIAL(warning) << "Failed to connect to the running instance";
            return false;
        }

        // The main instance may be starting or closing
        std::this_thread::sleep_for(HAND_OVER_INTERVAL);
    }
}

bool Application::ActivateOtherInstance()
{
    json j;
    j["files"] = m_options.files;
    j["magnet_links"] = m_options.magnets;
    j["silent"] = m_options.silent;
    j["save_path"] = m_options.save_path;

    // The other instance may be closing or hung. Do not show wx's error box.
    wxLogNull noLog;

    wxClient client;
    auto conn = client.MakeConnection(
        L"localhost",
        L"PicoTorrent",
        L"ApplicationOptions");

    if (!conn)
    {
        return false;
    }

    // Handing the options over is a success, so exit with 0, not 255
    if (conn->Execute(Utils::toStdWString(j.dump())))
    {
        SetErrorExitCode(0);
    }

    conn->Disconnect();

    return true;
}

void Application::WaitForPreviousInstance(long pid)
{
    HANDLE hProc = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (hProc == nullptr)
    {
        return;
    }
    // The previous instance started us and is shutting down. Saving resume
    // data can take a while, so wait without a time limit.
    WaitForSingleObject(hProc, INFINITE);
    CloseHandle(hProc);
}
