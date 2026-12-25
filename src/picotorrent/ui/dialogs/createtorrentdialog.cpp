#include "createtorrentdialog.hpp"

#include <filesystem>
#include <fstream>

#include <Windows.h>
#include <boost/log/trivial.hpp>
#include <fmt/format.h>
#include <fmt/xchar.h>
#include <libtorrent/add_torrent_params.hpp>
#include <libtorrent/create_torrent.hpp>
#include <libtorrent/torrent_info.hpp>
#include <wx/hyperlink.h>
#include <wx/tokenzr.h>

#include "../../bittorrent/session.hpp"
#include "../../buildinfo.hpp"
#include "../../core/utils.hpp"
#include "../translator.hpp"

wxDEFINE_EVENT(ptEVT_CREATE_TORRENT_THREAD_START, wxThreadEvent);
wxDEFINE_EVENT(ptEVT_CREATE_TORRENT_THREAD_STOP, wxThreadEvent);
wxDEFINE_EVENT(ptEVT_CREATE_TORRENT_THREAD_ERROR, wxThreadEvent);
wxDEFINE_EVENT(ptEVT_CREATE_TORRENT_THREAD_CANCELLED, wxThreadEvent);
wxDEFINE_EVENT(ptEVT_CREATE_TORRENT_THREAD_PROGRESS, wxThreadEvent);

namespace fs = std::filesystem;
namespace lt = libtorrent;
using pt::BitTorrent::Session;
using pt::UI::Dialogs::CreateTorrentDialog;

std::string branch_path(std::string const& f)
{
    if (f.empty())
        return f;

#ifdef TORRENT_WINDOWS
    if (f == "\\\\")
        return "";
#endif
    if (f == "/")
        return "";

    auto len = f.size();
    // if the last character is / or \ ignore it
    if (f[len - 1] == '/' || f[len - 1] == '\\')
        --len;
    while (len > 0)
    {
        --len;
        if (f[len] == '/' || f[len] == '\\')
            break;
    }

    if (f[len] == '/' || f[len] == '\\')
        ++len;
    return std::string(f.c_str(), len);
}

lt::error_code try_open_file(std::wstring const& path)
{
    HANDLE file = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);

    if (file == INVALID_HANDLE_VALUE)
    {
        return lt::error_code(static_cast<int>(GetLastError()), lt::system_category());
    }

    CloseHandle(file);
    return {};
}

enum class Mode
{
    v1,
    Hybrid,
    v2
};

struct CreateTorrentDialog::CreateTorrentParams
{
    std::string comment;
    std::string creator;
    std::string path;
    std::vector<std::string> trackers;
    std::vector<std::string> url_seeds;
    bool priv;
    bool add;
    Mode mode;
};

struct GenerateCancelled
{
};

struct ProgressPayload
{
    int totalPieces;
    int currentPiece;
};

struct StopPayload
{
    lt::entry e;
    std::string bp;
};

CreateTorrentDialog::CreateTorrentDialog(wxWindow* parent, wxWindowID id, std::shared_ptr<Session> session)
    : wxDialog(parent, id, i18n("create_torrent_dialog.title"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      m_session(session)
{
    auto pathSizer = new wxStaticBoxSizer(wxVERTICAL, this, i18n("create_torrent_dialog.files.title"));
    m_numFiles = new wxStaticText(pathSizer->GetStaticBox(), wxID_ANY, wxEmptyString);
    m_path = new wxTextCtrl(pathSizer->GetStaticBox(), ptID_TXT_PATH);
    m_path->SetFocus();
    m_selectFile = new wxButton(pathSizer->GetStaticBox(), ptID_BTN_BROWSE_FILE, i18n("create_torrent_dialog.files.select_file"));
    m_selectDir = new wxButton(pathSizer->GetStaticBox(), ptID_BTN_BROWSE_DIR, i18n("create_torrent_dialog.files.select_directory"));

    auto selectSizer = new wxBoxSizer(wxHORIZONTAL);
    selectSizer->Add(m_numFiles, 0, wxALIGN_CENTER_VERTICAL);
    selectSizer->AddStretchSpacer();
    selectSizer->Add(m_selectFile);
    selectSizer->AddSpacer(FromDIP(7));
    selectSizer->Add(m_selectDir);

    pathSizer->Add(m_path, 1, wxEXPAND | wxALL, FromDIP(3));
    pathSizer->Add(selectSizer, 0, wxEXPAND | wxALL, FromDIP(3));

    auto optionsSizer = new wxStaticBoxSizer(wxHORIZONTAL, this, i18n("create_torrent_dialog.options.title"));
    m_mode = new wxChoice(optionsSizer->GetStaticBox(), wxID_ANY);
    m_mode->Append(i18n("create_torrent_dialog.options.mode.v1"));
    m_mode->Append(i18n("create_torrent_dialog.options.mode.hybrid"));
    m_mode->Append(i18n("create_torrent_dialog.options.mode.v2"));
    m_mode->Select(1);

    m_private = new wxCheckBox(optionsSizer->GetStaticBox(), wxID_ANY, i18n("create_torrent_dialog.options.private"));
    m_addToSession = new wxCheckBox(optionsSizer->GetStaticBox(), wxID_ANY, i18n("create_torrent_dialog.options.add_to_session"));
    m_addToSession->SetValue(true);
    m_comment = new wxTextCtrl(optionsSizer->GetStaticBox(), wxID_ANY, wxEmptyString);
    m_creator = new wxTextCtrl(optionsSizer->GetStaticBox(), wxID_ANY, Utils::toStdWString(fmt::format("PicoTorrent {0}", pt::BuildInfo::version())));

    auto optionsGrid = new wxFlexGridSizer(2, FromDIP(7), FromDIP(25));
    optionsGrid->AddGrowableCol(1, 1);
    optionsGrid->Add(new wxStaticText(optionsSizer->GetStaticBox(), wxID_ANY, i18n("create_torrent_dialog.options.mode.title")), 0, wxALL, FromDIP(3));
    optionsGrid->Add(m_mode, 1, wxEXPAND | wxALL, FromDIP(3));
    optionsGrid->Add(new wxStaticText(optionsSizer->GetStaticBox(), wxID_ANY, i18n("create_torrent_dialog.options.comment")), 0, wxALL, FromDIP(3));
    optionsGrid->Add(m_comment, 1, wxEXPAND | wxALL, FromDIP(3));
    optionsGrid->Add(new wxStaticText(optionsSizer->GetStaticBox(), wxID_ANY, i18n("create_torrent_dialog.options.creator")), 0, wxALL, FromDIP(3));
    optionsGrid->Add(m_creator, 1, wxEXPAND | wxALL, FromDIP(3));
    optionsGrid->AddStretchSpacer(0);

    auto optsRowSizer = new wxBoxSizer(wxHORIZONTAL);
    optsRowSizer->Add(m_private, 1);
    optsRowSizer->Add(m_addToSession, 1);
    optionsGrid->Add(optsRowSizer, 1, wxALL, FromDIP(3));

    optionsSizer->Add(optionsGrid, 1, wxEXPAND);

    // Trackers
    auto trackersSizer = new wxStaticBoxSizer(wxVERTICAL, this, i18n("create_torrent_dialog.trackers"));
    m_trackers = new wxTextCtrl(trackersSizer->GetStaticBox(), wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxHSCROLL | wxTE_MULTILINE);
    trackersSizer->Add(m_trackers, 1, wxEXPAND);

    // URL seeds
    auto urlSeedsSizer = new wxStaticBoxSizer(wxVERTICAL, this, i18n("create_torrent_dialog.url_seeds"));
    m_urlSeeds = new wxTextCtrl(urlSeedsSizer->GetStaticBox(), wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxHSCROLL | wxTE_MULTILINE);
    urlSeedsSizer->Add(m_urlSeeds, 1, wxEXPAND);

    // Progress, in the bottom
    auto progressSizer = new wxBoxSizer(wxVERTICAL);
    m_status = new wxTextCtrl(this, wxID_ANY, fmt::format(i18n("create_torrent_dialog.status.title"), i18n("create_torrent_dialog.status.select_path")), wxDefaultPosition, wxDefaultSize, wxTE_READONLY | wxBORDER_NONE);
    m_progress = new wxGauge(this, wxID_ANY, 0);
    m_progress->SetRange(100);
    progressSizer->Add(m_status, 0, wxEXPAND);
    progressSizer->AddSpacer(FromDIP(3));
    progressSizer->Add(m_progress, 0, wxEXPAND);

    auto buttonsSizer = new wxBoxSizer(wxHORIZONTAL);
    m_create = new wxButton(this, ptID_BTN_CREATE_TORRENT, i18n("create_torrent_dialog.create"));
    m_create->Disable();
    m_create->SetDefault();

    buttonsSizer->Add(new wxHyperlinkCtrl(this, wxID_ANY, i18n("create_torrent_dialog.help_link"), L"https://github.com/icmx/picotorrent/blob/master/docs/creating-torrents.md"), 0, wxALIGN_CENTER_VERTICAL);
    buttonsSizer->AddStretchSpacer();
    buttonsSizer->Add(m_create);
    buttonsSizer->AddSpacer(FromDIP(7));
    buttonsSizer->Add(new wxButton(this, wxID_CANCEL, i18n("common.button.cancel")));

    auto sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(pathSizer, 0, wxEXPAND | wxALL, FromDIP(11));
    sizer->Add(optionsSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(11));
    sizer->Add(trackersSizer, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(11));
    sizer->Add(urlSeedsSizer, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(11));
    sizer->Add(progressSizer, 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(11));
    sizer->Add(buttonsSizer, 0, wxEXPAND | wxALL, FromDIP(11));

    this->SetSizerAndFit(sizer);
    this->SetSize(FromDIP(wxSize(400, 600)));

    this->Bind(wxEVT_BUTTON, &CreateTorrentDialog::OnBrowsePath, this, ptID_BTN_BROWSE_DIR);
    this->Bind(wxEVT_BUTTON, &CreateTorrentDialog::OnBrowsePath, this, ptID_BTN_BROWSE_FILE);
    this->Bind(wxEVT_BUTTON, &CreateTorrentDialog::OnCreateTorrent, this, ptID_BTN_CREATE_TORRENT);

    this->Bind(ptEVT_CREATE_TORRENT_THREAD_START,
               [this](wxThreadEvent&) {
                   m_status->ChangeValue(fmt::format(i18n("create_torrent_dialog.status.title"), i18n("create_torrent_dialog.status.adding_files")));
                   this->SetEnabledState(false);
               });

    this->Bind(ptEVT_CREATE_TORRENT_THREAD_CANCELLED, [this](wxThreadEvent&) { FinishWorker(); });

    this->Bind(ptEVT_CREATE_TORRENT_THREAD_ERROR,
               [this](wxThreadEvent& evt) {
                   if (!FinishWorker())
                   {
                       return;
                   }

                   this->SetCursor(wxCURSOR_DEFAULT);
                   this->SetEnabledState(true);

                   std::string err = evt.GetPayload<std::string>();
                   wxMessageBox(Utils::toStdWString(err), L"PicoTorrent", wxICON_ERROR, this);

                   m_status->ChangeValue(fmt::format(i18n("create_torrent_dialog.status.title"), Utils::toStdWString(err)));
               });

    this->Bind(ptEVT_CREATE_TORRENT_THREAD_STOP,
               [this](wxThreadEvent& evt) {
                   if (!FinishWorker())
                   {
                       return;
                   }

                   this->SetCursor(wxCURSOR_DEFAULT);
                   this->SetEnabledState(true);

                   m_status->ChangeValue(fmt::format(i18n("create_torrent_dialog.status.title"), i18n("create_torrent_dialog.status.saving_torrent")));

                   wxFileDialog save(
                       this,
                       wxEmptyString,
                       wxEmptyString,
                       wxEmptyString,
                       L"Torrent file (*.torrent)|*.torrent",
                       wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

                   if (save.ShowModal() != wxID_OK)
                   {
                       m_status->ChangeValue(fmt::format(i18n("create_torrent_dialog.status.title"), i18n("create_torrent_dialog.status.ready")));
                       return;
                   }

                   auto sp = evt.GetPayload<StopPayload>();
                   {
                       std::ofstream out(fs::path(save.GetPath().ToStdWstring()), std::ios_base::binary);
                       lt::bencode(std::ostream_iterator<char>(out), sp.e);
                   }

                   if (m_addToSession->IsChecked())
                   {
                       lt::add_torrent_params p;
                       p.save_path = sp.bp;
                       p.ti = std::make_shared<lt::torrent_info>(Utils::toStdString(save.GetPath()));
                       m_session->AddTorrent(p);
                   }

                   Close();
               });

    this->Bind(ptEVT_CREATE_TORRENT_THREAD_PROGRESS,
               [this](wxThreadEvent& evt) {
                   auto pp = evt.GetPayload<ProgressPayload>();
                   m_status->ChangeValue(
                       fmt::format(
                           i18n("create_torrent_dialog.status.title"),
                           fmt::format(
                               i18n("create_torrent_dialog.status.hashing_piece"), pp.currentPiece + 1, pp.totalPieces)));

                   float progress = 0;

                   if (pp.currentPiece > 0)
                   {
                       progress = (pp.currentPiece + 1) / float(pp.totalPieces);
                   }

                   m_progress->SetValue(static_cast<int>(progress * 100));
               });

    this->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { UpdateState(); }, ptID_TXT_PATH);
    this->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Close(); }, wxID_CANCEL);
    this->Bind(wxEVT_CLOSE_WINDOW, &CreateTorrentDialog::OnClose, this);
}

CreateTorrentDialog::~CreateTorrentDialog()
{
    m_cancelled = true;

    if (m_worker.joinable())
    {
        m_worker.join();
    }
}

bool CreateTorrentDialog::FinishWorker()
{
    m_worker.join();

    if (m_cancelled)
    {
        Destroy();
        return false;
    }

    return true;
}

void CreateTorrentDialog::GenerateTorrent(std::unique_ptr<CreateTorrentParams> p)
{
    auto throwIfCancelled = [this] {
        if (m_cancelled)
        {
            throw GenerateCancelled();
        }
    };

    wxQueueEvent(this, new wxThreadEvent(ptEVT_CREATE_TORRENT_THREAD_START));

    lt::create_flags_t flags = {};
    if (p->mode == Mode::v1)
    {
        flags = lt::create_torrent::v1_only;
    }
    if (p->mode == Mode::v2)
    {
        flags = lt::create_torrent::v2_only;
    }

    lt::file_storage fs;
    lt::add_files(
        fs,
        p->path,
        [&throwIfCancelled](std::string const&) {
            throwIfCancelled();
            return true;
        },
        flags);

    lt::create_torrent ct(fs, 0, flags);
    ct.set_comment(p->comment.c_str());
    ct.set_creator(p->creator.c_str());
    ct.set_priv(p->priv);

    for (size_t i = 0; i < p->trackers.size(); i++)
    {
        // Add one tracker per tier - this can of course be changed to something more advanced
        // in the future but for now I think this is the most sensible. Also, dont add more
        // than int32.MAX trackers, OK? :)
        ct.add_tracker(p->trackers.at(i), static_cast<int>(i));
    }

    for (size_t i = 0; i < p->url_seeds.size(); i++)
    {
        ct.add_url_seed(p->url_seeds.at(i));
    }

    std::string branch = branch_path(p->path);

    lt::error_code ec;
    lt::set_piece_hashes(
        ct,
        branch,
        [this, &ct, &throwIfCancelled](lt::piece_index_t idx) {
            throwIfCancelled();

            ProgressPayload pp;
            pp.currentPiece = static_cast<int>(idx);
            pp.totalPieces = ct.num_pieces();

            auto evt = new wxThreadEvent(ptEVT_CREATE_TORRENT_THREAD_PROGRESS);
            evt->SetPayload(pp);

            wxQueueEvent(this, evt);
        },
        ec);

    if (ec)
    {
        std::string message = ec.message();

        // libtorrent can replace the real error with "operation aborted" and
        // never names the file
        for (lt::file_index_t idx : ct.files().file_range())
        {
            throwIfCancelled();

            if (ct.files().pad_file_at(idx))
            {
                continue;
            }

            std::wstring path = Utils::toStdWString(ct.files().file_path(idx, branch));

            // libtorrent can open longer paths, CreateFileW can not
            if (path.size() >= MAX_PATH)
            {
                continue;
            }

            if (lt::error_code openError = try_open_file(path))
            {
                message = fmt::format("{}: {}", ct.files().file_path(idx), openError.message());
                break;
            }
        }

        BOOST_LOG_TRIVIAL(error) << "Error when setting piece hashes: " << ec << ", " << message;
        auto err = new wxThreadEvent(ptEVT_CREATE_TORRENT_THREAD_ERROR);
        err->SetPayload<std::string>(message);
        wxQueueEvent(this, err);
        return;
    }

    StopPayload sp;
    sp.bp = branch;
    sp.e = ct.generate();

    auto sevt = new wxThreadEvent(ptEVT_CREATE_TORRENT_THREAD_STOP);
    sevt->SetPayload(sp);

    wxQueueEvent(this, sevt);
}

void CreateTorrentDialog::OnBrowsePath(wxCommandEvent& evt)
{
    switch (evt.GetId())
    {
    case ptID_BTN_BROWSE_DIR: {
        wxDirDialog dlg(this);
        if (dlg.ShowModal() != wxID_OK)
        {
            return;
        }
        m_path->SetValue(dlg.GetPath());
        break;
    }
    case ptID_BTN_BROWSE_FILE: {
        wxFileDialog dlg(this);
        if (dlg.ShowModal() != wxID_OK)
        {
            return;
        }
        m_path->SetValue(dlg.GetPath());
        break;
    }
    }
}

void CreateTorrentDialog::OnClose(wxCloseEvent&)
{
    if (m_worker.joinable())
    {
        m_cancelled = true;
        Hide();
        return;
    }

    Destroy();
}

void CreateTorrentDialog::OnCreateTorrent(wxCommandEvent&)
{
    if (m_worker.joinable())
    {
        return;
    }

    fs::path p = m_path->GetValue().ToStdWstring();

    if (!fs::exists(p))
    {
        wxMessageBox(i18n("create_torrent_dialog.path_not_found"), L"PicoTorrent", wxICON_WARNING, this);
        m_path->SetFocus();
        return;
    }

    auto params = std::make_unique<CreateTorrentParams>();
    params->comment = Utils::toStdString(m_comment->GetValue());
    params->creator = Utils::toStdString(m_creator->GetValue());
    params->path = Utils::toStdString(m_path->GetValue());
    params->priv = m_private->IsChecked();
    params->add = m_addToSession->IsChecked();
    params->mode = static_cast<Mode>(m_mode->GetSelection());

    {
        wxStringTokenizer tokenizer(m_trackers->GetValue());
        while (tokenizer.HasMoreTokens())
        {
            params->trackers.push_back(Utils::toStdString(tokenizer.GetNextToken()));
        }
    }

    {
        wxStringTokenizer tokenizer(m_urlSeeds->GetValue());
        while (tokenizer.HasMoreTokens())
        {
            params->url_seeds.push_back(Utils::toStdString(tokenizer.GetNextToken()));
        }
    }

    m_worker = std::thread(
        [this, params = std::move(params)]() mutable {
            try
            {
                GenerateTorrent(std::move(params));
            }
            catch (GenerateCancelled const&)
            {
                wxQueueEvent(this, new wxThreadEvent(ptEVT_CREATE_TORRENT_THREAD_CANCELLED));
            }
            catch (std::exception const& ex)
            {
                BOOST_LOG_TRIVIAL(error) << "Failed to create torrent: " << ex.what();
                auto err = new wxThreadEvent(ptEVT_CREATE_TORRENT_THREAD_ERROR);
                err->SetPayload<std::string>(ex.what());
                wxQueueEvent(this, err);
            }
        });
    this->SetCursor(wxCURSOR_WAIT);
}

void CreateTorrentDialog::SetEnabledState(bool state)
{
    m_path->Enable(state);
    m_selectDir->Enable(state);
    m_selectFile->Enable(state);
    m_mode->Enable(state);
    m_private->Enable(state);
    m_addToSession->Enable(state);
    m_creator->Enable(state);
    m_comment->Enable(state);
    m_trackers->Enable(state);
    m_urlSeeds->Enable(state);
    m_create->Enable(state);
}

void CreateTorrentDialog::UpdateState()
{
    if (m_path->GetValue().IsEmpty())
    {
        m_status->ChangeValue(
            fmt::format(i18n("create_torrent_dialog.status.title"), i18n("create_torrent_dialog.status.select_path")));
        m_create->Disable();
    }
    else
    {
        m_status->ChangeValue(
            fmt::format(i18n("create_torrent_dialog.status.title"), i18n("create_torrent_dialog.status.ready")));
        m_create->Enable();
    }
}
