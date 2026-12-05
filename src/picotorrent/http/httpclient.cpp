#include "httpclient.hpp"

#include <vector>

struct State
{
    ~State()
    {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
    }

    std::shared_ptr<pt::Http::HttpClient> client;
    std::function<void(int, std::string const&)> callback;
    HINTERNET hConnect;
    HINTERNET hRequest;
    std::vector<char> buffer;
    std::string response;
    int statusCode = 0;
};

static void Complete(State* state)
{
    wxTheApp->CallAfter(
        [state]()
        {
            state->callback(state->statusCode, state->response);
            delete state;
        });
}

using pt::Http::HttpClient;

HttpClient::HttpClient()
{
    m_session = WinHttpOpen(
        L"PicoTorrent/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        WINHTTP_FLAG_ASYNC);

    WinHttpSetStatusCallback(
        m_session,
        &HttpClient::StatusCallbackProxy,
        WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS,
        NULL);
}

HttpClient::~HttpClient()
{
    WinHttpCloseHandle(m_session);
}

void HttpClient::Get(wxString const& url, std::function<void(int, std::string const&)> const& callback)
{
    // Crack URI
    URL_COMPONENTS uc = { sizeof(URL_COMPONENTS) };
    uc.dwSchemeLength = DWORD(-1);
    uc.dwHostNameLength = DWORD(-1);
    uc.dwUrlPathLength = DWORD(-1);
    uc.dwExtraInfoLength = DWORD(-1);
    WinHttpCrackUrl(url.wc_str(), static_cast<DWORD>(url.size()), 0, &uc);

    std::wstring scheme(uc.lpszScheme, uc.dwSchemeLength);
    bool secure = scheme == L"https";

    std::wstring host(uc.lpszHostName, uc.dwHostNameLength);
    HINTERNET hConnect = WinHttpConnect(m_session, host.c_str(), uc.nPort, NULL);
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", uc.lpszUrlPath, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);

    auto state = new State();
    state->callback = callback;
    state->client = shared_from_this();
    state->hConnect = hConnect;
    state->hRequest = hRequest;

    WinHttpSendRequest(
        hRequest,
        WINHTTP_NO_ADDITIONAL_HEADERS,
        NULL,
        WINHTTP_NO_REQUEST_DATA,
        0,
        0,
        reinterpret_cast<DWORD_PTR>(state));
}

void HttpClient::StatusCallbackProxy(HINTERNET, DWORD_PTR dwContext, DWORD dwInternetStatus, LPVOID lpStatusInformation, DWORD dwStatusInformationLength)
{
    State* state = reinterpret_cast<State*>(dwContext);

    switch (dwInternetStatus)
    {
    case WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE:
    {
        DWORD available = *static_cast<LPDWORD>(lpStatusInformation);

        if (available == 0)
        {
            Complete(state);
            break;
        }

        state->buffer.resize(available);

        WinHttpReadData(
            state->hRequest,
            state->buffer.data(),
            available,
            NULL);

        break;
    }

    case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE:
    {
        DWORD statusCode = 0;
        DWORD size = sizeof(statusCode);

        WinHttpQueryHeaders(
            state->hRequest,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &statusCode,
            &size,
            WINHTTP_NO_HEADER_INDEX);

        state->statusCode = static_cast<int>(statusCode);
        WinHttpQueryDataAvailable(state->hRequest, NULL);
        break;
    }

    case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
    {
        // Zero bytes read means the response has ended.
        if (dwStatusInformationLength == 0)
        {
            Complete(state);
            break;
        }

        state->response.append(state->buffer.data(), dwStatusInformationLength);
        WinHttpQueryDataAvailable(state->hRequest, NULL);
        break;
    }

    case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
    {
        WinHttpReceiveResponse(state->hRequest, NULL);
        break;
    }
    }
}
