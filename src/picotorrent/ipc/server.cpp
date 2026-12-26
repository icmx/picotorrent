#include "server.hpp"

#include "applicationoptionsconnection.hpp"
#include "../ui/mainframe.hpp"

using pt::IPC::Server;

Server::Server(pt::UI::MainFrame* mainFrame)
    : m_frame(mainFrame)
{
    Create(L"PicoTorrent");
}

Server::~Server()
{
}

wxConnectionBase* Server::OnAcceptConnection(const wxString& topic)
{
    // wxWidgets mixes up connections that are opened at the same time.
    // Refuse a new one until the previous one has its handle.
    for (wxDDEConnection* connection : GetConnections())
    {
        if (connection->m_hConv == nullptr)
        {
            return nullptr;
        }
    }

    if (topic == L"ApplicationOptions")
    {
        return new ApplicationOptionsConnection(m_frame);
    }

    return nullptr;
}
