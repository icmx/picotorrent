#include "torrentdetailsoverviewpanel.hpp"

#include <fmt/format.h>
#include <fmt/xchar.h>
#include <wx/clipbrd.h>
#include <wx/dcbuffer.h>
#include <wx/sizer.h>

#include <libtorrent/torrent_status.hpp>

#include "../bittorrent/torrenthandle.hpp"
#include "../bittorrent/torrentstatus.hpp"
#include "../core/utils.hpp"
#include "../core/configuration.hpp"
#include "formatting.hpp"
#include "translator.hpp"
#include "widgets/pieceprogressbar.hpp"

using pt::UI::InfoHashStaticText;
using pt::UI::TorrentDetailsOverviewPanel;

static const char* EmptyLabel = "-";

static wxStaticText* BoldLabel(wxWindow* parent, wxWindowID id, wxString const& text)
{
    auto s = new wxStaticText(parent, id, text);
    auto f = s->GetFont();
    f.SetWeight(wxFONTWEIGHT_BOLD);
    s->SetFont(f);
    return s;
}

std::wstring SecondsToFriendly(std::chrono::seconds secs)
{
    std::chrono::hours hours_left = std::chrono::duration_cast<std::chrono::hours>(secs);
    std::chrono::minutes min_left = std::chrono::duration_cast<std::chrono::minutes>(secs - hours_left);
    std::chrono::seconds sec_left = std::chrono::duration_cast<std::chrono::seconds>(secs - hours_left - min_left);

    if (hours_left.count() <= 0)
    {
        if (min_left.count() <= 0)
        {
            return fmt::format(
                i18n("common.format.eta_s"),
                sec_left.count());
        }

        return fmt::format(
            i18n("common.format.eta_ms"),
            min_left.count(),
            sec_left.count());
    }

    return fmt::format(
        i18n("common.format.eta_hms"),
        hours_left.count(),
        min_left.count(),
        sec_left.count());
}

class CopyableStaticText : public wxStaticText
{
public:
    CopyableStaticText(wxWindow* parent)
        : wxStaticText(parent, wxID_ANY, EmptyLabel, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END | wxST_NO_AUTORESIZE)
    {
        this->Bind(wxEVT_RIGHT_DOWN,
                   [this](wxMouseEvent const&) {
                       wxMenu menu;
                       this->AppendCopyItems(menu);

                       if (menu.GetMenuItemCount() > 0)
                       {
                           PopupMenu(&menu);
                       }
                   });
    }

protected:
    virtual void AppendCopyItems(wxMenu& menu)
    {
        if (this->GetLabel() != EmptyLabel)
        {
            AppendCopyItem(menu, i18n("torrent_details.overview.menu.copy"), this->GetLabel());
        }
    }

    static void AppendCopyItem(wxMenu& menu, wxString const& label, wxString const& value)
    {
        wxMenuItem* item = menu.Append(wxID_ANY, label);

        menu.Bind(
            wxEVT_MENU,
            [value](wxCommandEvent const&) {
                if (wxTheClipboard->Open())
                {
                    wxTheClipboard->SetData(new wxTextDataObject(value));
                    wxTheClipboard->Close();
                }
            },
            item->GetId());
    }
};

// Shows the v1 and v2 info hashes of a torrent and copies each one separately
class pt::UI::InfoHashStaticText : public CopyableStaticText
{
public:
    using CopyableStaticText::CopyableStaticText;

    void SetHashes(std::string const& v1, std::string const& v2)
    {
        m_v1 = v1;
        m_v2 = v2;

        if (v1.empty() && v2.empty())
        {
            this->SetLabel(EmptyLabel);
        }
        else if (v1.empty() || v2.empty())
        {
            this->SetLabel(v1 + v2);
        }
        else
        {
            this->SetLabel(v1 + " " + v2);
        }
    }

protected:
    void AppendCopyItems(wxMenu& menu) override
    {
        if (!m_v1.empty())
        {
            AppendCopyItem(menu, i18n("torrent_details.overview.menu.copy_info_hash_v1"), m_v1);
        }

        if (!m_v2.empty())
        {
            AppendCopyItem(menu, i18n("torrent_details.overview.menu.copy_info_hash_v2"), m_v2);
        }
    }

private:
    std::string m_v1;
    std::string m_v2;
};

TorrentDetailsOverviewPanel::TorrentDetailsOverviewPanel(wxWindow* parent, wxWindowID id, bool isDarkMode, int cols, bool showPieceProgress)
    : wxScrolledWindow(parent, id),
      m_pieceProgress(nullptr),
      m_name(new CopyableStaticText(this)),
      m_isDarkMode(isDarkMode),
      m_infoHash(new InfoHashStaticText(this)),
      m_savePath(new CopyableStaticText(this)),
      m_pieces(new CopyableStaticText(this)),
      m_comment(new CopyableStaticText(this)),
      m_size(new CopyableStaticText(this)),
      m_priv(new CopyableStaticText(this)),
      m_ratio(new CopyableStaticText(this)),
      m_lastDownload(new CopyableStaticText(this)),
      m_lastUpload(new CopyableStaticText(this)),
      m_totalDownload(new CopyableStaticText(this)),
      m_totalUpload(new CopyableStaticText(this))
{
    m_sizer = new wxFlexGridSizer(cols * 2, FromDIP(10), FromDIP(10));

    for (int i = 0; i < cols; i++)
    {
        m_sizer->AddGrowableCol(i * 2 + 1, 1);
    }

    m_sizer->Add(BoldLabel(this, wxID_ANY, i18n("torrent_details.overview.name")));
    m_sizer->Add(m_name, 0, wxEXPAND);
    m_sizer->Add(BoldLabel(this, wxID_ANY, i18n("torrent_details.overview.info_hash")));
    m_sizer->Add(m_infoHash, 0, wxEXPAND);

    m_sizer->Add(BoldLabel(this, wxID_ANY, i18n("torrent_details.overview.save_path")));
    m_sizer->Add(m_savePath, 0, wxEXPAND);
    m_sizer->Add(BoldLabel(this, wxID_ANY, i18n("torrent_details.overview.pieces")));
    m_sizer->Add(m_pieces, 0, wxEXPAND);

    m_sizer->Add(BoldLabel(this, wxID_ANY, i18n("torrent_details.overview.comment")));
    m_sizer->Add(m_comment, 0, wxEXPAND);
    m_sizer->Add(BoldLabel(this, wxID_ANY, i18n("torrent_details.overview.size")));
    m_sizer->Add(m_size, 0, wxEXPAND);

    m_sizer->Add(BoldLabel(this, wxID_ANY, i18n("torrent_details.overview.private.title")));
    m_sizer->Add(m_priv, 0, wxEXPAND);
    m_sizer->Add(BoldLabel(this, wxID_ANY, i18n("torrent_details.overview.ratio")));
    m_sizer->Add(m_ratio, 0, wxEXPAND);

    m_sizer->Add(BoldLabel(this, wxID_ANY, i18n("torrent_details.overview.last_download")));
    m_sizer->Add(m_lastDownload, 0, wxEXPAND);
    m_sizer->Add(BoldLabel(this, wxID_ANY, i18n("torrent_details.overview.last_upload")));
    m_sizer->Add(m_lastUpload, 0, wxEXPAND);

    m_sizer->Add(BoldLabel(this, wxID_ANY, i18n("torrent_details.overview.total_download")));
    m_sizer->Add(m_totalDownload, 0, wxEXPAND);
    m_sizer->Add(BoldLabel(this, wxID_ANY, i18n("torrent_details.overview.total_upload")));
    m_sizer->Add(m_totalUpload, 0, wxEXPAND);

    m_mainSizer = new wxBoxSizer(wxVERTICAL);

    if (showPieceProgress)
    {
        m_pieceProgress = new Widgets::PieceProgressBar(this, wxID_ANY, m_isDarkMode);
        m_mainSizer->Add(m_pieceProgress, 0, wxEXPAND | wxTOP | wxRIGHT | wxLEFT, FromDIP(5));
    }

    m_mainSizer->Add(m_sizer, 1, wxALL | wxEXPAND, FromDIP(5));

    this->SetSizer(m_mainSizer);
    this->FitInside();
    this->SetScrollRate(5, 5);
}

void TorrentDetailsOverviewPanel::Refresh(pt::BitTorrent::TorrentHandle* torrent)
{
    auto status = torrent->Status();

    if (m_pieceProgress != nullptr)
    {
        m_pieceProgress->UpdateBitfield(status.pieces);
    }

    m_name->SetLabel(Utils::toStdWString(status.name));
    m_savePath->SetLabel(Utils::toStdWString(status.savePath));
    m_infoHash->SetHashes(status.infoHashV1, status.infoHashV2);
    m_pieces->SetLabel(
        fmt::format(
            i18n("common.format.part_of_total"),
            status.pieces.count(),
            status.pieces.size()));
    m_ratio->SetLabel(
        fmt::format("{:.3f}", status.ratio));

    std::wstring activityDown = i18n("torrent_details.overview.last_activity.never");
    std::wstring activityUp = i18n("torrent_details.overview.last_activity.never");

    if (status.lastDownload.count() >= 0)
    {
        activityDown = status.lastDownload.count() < 2
                           ? i18n("torrent_details.overview.last_activity.just_now")
                           : SecondsToFriendly(status.lastDownload);
    }

    if (status.lastUpload.count() >= 0)
    {
        activityUp = status.lastUpload.count() < 2
                         ? i18n("torrent_details.overview.last_activity.just_now")
                         : SecondsToFriendly(status.lastUpload);
    }

    m_lastDownload->SetLabel(activityDown);
    m_lastUpload->SetLabel(activityUp);
    m_totalDownload->SetLabel(
        UI::FormatFileSize(status.allTimeDownload));
    m_totalUpload->SetLabel(
        UI::FormatFileSize(status.allTimeUpload));

    if (auto tf = status.torrentFile.lock())
    {
        m_comment->SetLabel(tf->comment());
        m_priv->SetLabel(
            tf->priv()
                ? i18n("torrent_details.overview.private.yes")
                : i18n("torrent_details.overview.private.no"));

        if (tf->total_size() != status.totalWanted)
        {
            m_size->SetLabel(
                fmt::format(
                    i18n("common.format.part_of_total"),
                    UI::FormatFileSize(status.totalWanted),
                    UI::FormatFileSize(tf->total_size())));
        }
        else
        {
            m_size->SetLabel(
                UI::FormatFileSize(status.totalWanted));
        }
    }

    this->Layout();
}

void TorrentDetailsOverviewPanel::Reset()
{
    if (m_pieceProgress != nullptr)
    {
        m_pieceProgress->UpdateBitfield({});
    }

    m_name->SetLabel(EmptyLabel);
    m_infoHash->SetHashes("", "");
    m_savePath->SetLabel(EmptyLabel);
    m_pieces->SetLabel(EmptyLabel);
    m_comment->SetLabel(EmptyLabel);
    m_size->SetLabel(EmptyLabel);
    m_priv->SetLabel(EmptyLabel);
    m_ratio->SetLabel(EmptyLabel);
    m_lastDownload->SetLabel(EmptyLabel);
    m_lastUpload->SetLabel(EmptyLabel);
    m_totalDownload->SetLabel(EmptyLabel);
    m_totalUpload->SetLabel(EmptyLabel);
}

void TorrentDetailsOverviewPanel::UpdateView(int cols, bool showPieceProgress)
{
    if (showPieceProgress && m_pieceProgress == nullptr)
    {
        m_pieceProgress = new Widgets::PieceProgressBar(this, wxID_ANY, m_isDarkMode);
        m_mainSizer->Insert(0, m_pieceProgress, 0, wxEXPAND | wxTOP | wxRIGHT | wxLEFT, FromDIP(5));
    }
    else if (!showPieceProgress && m_pieceProgress != nullptr)
    {
        m_mainSizer->Remove(0);

        delete m_pieceProgress;
        m_pieceProgress = nullptr;
    }

    for (int i = 0; i < m_sizer->GetCols(); i++)
    {
        if (m_sizer->IsColGrowable(i))
        {
            m_sizer->RemoveGrowableCol(i);
        }
    }

    m_sizer->SetCols(cols * 2);

    for (int i = 0; i < cols; i++)
    {
        m_sizer->AddGrowableCol(i * 2 + 1, 1);
    }

    this->Layout();
    this->FitInside();
}
