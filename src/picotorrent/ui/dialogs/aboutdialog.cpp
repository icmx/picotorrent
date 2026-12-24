#include "aboutdialog.hpp"

#include <sstream>

#include <boost/version.hpp>
#include <fmt/core.h>
#include <libtorrent/version.hpp>
#include <nlohmann/json.hpp>
#include <openssl/opensslv.h>
#include <sqlite3.h>
#include <wx/hyperlink.h>
#include <wx/listctrl.h>
#include <wx/statbmp.h>
#include <wx/sizer.h>
#include <wx/version.h>

#include "../../buildinfo.hpp"
#include "../formatting.hpp"
#include "../translator.hpp"

using json = nlohmann::json;
using pt::UI::Dialogs::AboutDialog;

AboutDialog::AboutDialog(wxWindow* parent, wxWindowID id)
    : wxDialog(parent, id, i18n("about_dialog.title"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
    wxIcon icon(L"AppIcon", wxBITMAP_TYPE_ICO_RESOURCE, 128, 128);
    auto bmp = new wxStaticBitmap(this, wxID_ANY, icon);

    auto lv = new wxListView(this);
    lv->AppendColumn(i18n("about_dialog.column.component"), wxLIST_FORMAT_LEFT, FromDIP(200));
    lv->AppendColumn(i18n("about_dialog.column.version"), wxLIST_FORMAT_LEFT, FromDIP(80));
    lv->AppendColumn(i18n("about_dialog.column.commitish"), wxLIST_FORMAT_LEFT, FromDIP(80));

    std::wstringstream boostVersion;
    boostVersion << BOOST_VERSION / 100000 << "."
                 << BOOST_VERSION / 100 % 1000 << "."
                 << BOOST_VERSION % 100;

    std::wstringstream fmtVersion;
    fmtVersion << FMT_VERSION / 10000 << "."
               << FMT_VERSION % 10000 / 100 << "."
               << FMT_VERSION % 100;

    std::wstringstream nljson;
    nljson << NLOHMANN_JSON_VERSION_MAJOR << "."
           << NLOHMANN_JSON_VERSION_MINOR << "."
           << NLOHMANN_JSON_VERSION_PATCH;

    lv->InsertItem(lv->GetItemCount(), L"Boost");
    lv->SetItem(lv->GetItemCount() - 1, 1, boostVersion.str());
    lv->SetItem(lv->GetItemCount() - 1, 2, EmptyLabel);

    lv->InsertItem(lv->GetItemCount(), L"fmt");
    lv->SetItem(lv->GetItemCount() - 1, 1, fmtVersion.str());
    lv->SetItem(lv->GetItemCount() - 1, 2, EmptyLabel);

    lv->InsertItem(lv->GetItemCount(), L"nlohmann-json");
    lv->SetItem(lv->GetItemCount() - 1, 1, nljson.str());
    lv->SetItem(lv->GetItemCount() - 1, 2, EmptyLabel);

    lv->InsertItem(lv->GetItemCount(), wxASCII_STR(OPENSSL_VERSION_TEXT));
    lv->SetItem(lv->GetItemCount() - 1, 1, EmptyLabel);
    lv->SetItem(lv->GetItemCount() - 1, 2, EmptyLabel);

    lv->InsertItem(lv->GetItemCount(), L"PicoTorrent");
    lv->SetItem(lv->GetItemCount() - 1, 1, wxASCII_STR(BuildInfo::semver()));
    lv->SetItem(lv->GetItemCount() - 1, 2, wxASCII_STR(BuildInfo::commitish()));

    lv->InsertItem(lv->GetItemCount(), L"Rasterbar-libtorrent");
    lv->SetItem(lv->GetItemCount() - 1, 1, wxASCII_STR(LIBTORRENT_VERSION));
    lv->SetItem(lv->GetItemCount() - 1, 2, EmptyLabel);

    lv->InsertItem(lv->GetItemCount(), L"SQLite");
    lv->SetItem(lv->GetItemCount() - 1, 1, wxASCII_STR(SQLITE_VERSION));
    lv->SetItem(lv->GetItemCount() - 1, 2, EmptyLabel);

    lv->InsertItem(lv->GetItemCount(), L"wxWidgets");
    lv->SetItem(lv->GetItemCount() - 1, 1, wxVERSION_NUM_DOT_STRING_T);
    lv->SetItem(lv->GetItemCount() - 1, 2, EmptyLabel);

    auto desc = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY);
    desc->AppendText(i18n("about_dialog.description"));

    auto footerSizer = new wxBoxSizer(wxHORIZONTAL);
    footerSizer->Add(new wxStaticText(this, wxID_ANY, i18n("about_dialog.copyright")));
    footerSizer->AddStretchSpacer();
    footerSizer->Add(new wxHyperlinkCtrl(this, wxID_ANY, L"https://github.com/icmx/picotorrent", L"https://github.com/icmx/picotorrent"));

    auto border = FromDIP(11);
    auto sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(bmp, 0, wxLEFT | wxRIGHT | wxTOP | wxCENTER, border);
    sizer->AddSpacer(FromDIP(11));
    sizer->Add(desc, 0, wxEXPAND | wxLEFT | wxRIGHT, border);
    sizer->AddSpacer(FromDIP(7));
    sizer->Add(lv, wxSizerFlags(1).Border(wxLEFT | wxRIGHT, border).Expand());
    sizer->AddSpacer(FromDIP(7));
    sizer->Add(footerSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, border);

    this->SetSizerAndFit(sizer);
    this->SetSize(FromDIP(wxSize(300, 450)));
}

AboutDialog::~AboutDialog()
{
}
