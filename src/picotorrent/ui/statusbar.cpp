#include "statusbar.hpp"

#include <fmt/format.h>
#include <fmt/xchar.h>

#include "formatting.hpp"
#include "translator.hpp"

using pt::UI::StatusBar;

StatusBar::StatusBar(wxWindow* parent)
    : wxStatusBar(parent, wxID_ANY)
{
    int widths[] =
        {
            -1,
            -1,
            -1,
            -1};

    SetFieldsCount(4);
    SetStatusWidths(4, widths);
}

void StatusBar::UpdateDhtNodesCount(int64_t nodes)
{
    if (nodes < 0)
    {
        SetStatusText(i18n("status_bar.dht_disabled"), 1);
    }
    else
    {
        SetStatusText(fmt::format(i18n("status_bar.dht_nodes"), nodes), 1);
    }
}

void StatusBar::UpdateTorrentCount(int64_t torrents)
{
    SetStatusText(fmt::format(i18n("status_bar.torrents"), torrents), 0);
}

void StatusBar::UpdateTransferRates(int64_t downSpeed, int64_t upSpeed)
{
    SetStatusText(fmt::format(i18n("status_bar.transfer_speed"), UI::FormatFileSize(downSpeed), UI::FormatFileSize(upSpeed)), 2);
}

void StatusBar::UpdateIPFilterStatus(bool enabled)
{
    if (enabled)
    {
        SetStatusText(i18n("status_bar.ip_filter_enabled"), 3);
    }
    else
    {
        SetStatusText(i18n("status_bar.ip_filter_disabled"), 3);
    }
}
