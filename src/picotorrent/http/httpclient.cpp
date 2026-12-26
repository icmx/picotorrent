#include "httpclient.hpp"

#include <vector>

#include <boost/log/trivial.hpp>

struct State
{
    ~State()
    {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
    }

    std::shared_ptr<pt::Http::HttpClient> client;
    std::function<void(int, std::string const&)> callback;
    HINTERNET hConnect = nullptr;
    HINTERNET hRequest = nullptr;
    std::vector<char> buffer;
    std::string response;
    int statusCode = 0;
};

static void Complete(State* state)
{
    wxTheApp->CallAfter(
        [state]() {
            state->callback(state->statusCode, state->response);
            delete state;
        });
}

static void Fail(State* state, char const* operation, DWORD error)
{
    BOOST_LOG_TRIVIAL(error) << "HTTP request failed in " << operation << ", error " << error;
    state->statusCode = 0;
    Complete(state);
}

using pt::Http::HttpClient;

HttpClient::HttpClient()
{
    m_session = WinHttpOpen(
        L"PicoTorrent/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        WINHTTP_FLAG_ASYNC);

    WinHttpSetStatusCallback(
        m_session,
        &HttpClient::StatusCallbackProxy,
        WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS,
        0);
}

HttpClient::~HttpClient()
{
    WinHttpCloseHandle(m_session);
}

void HttpClient::Get(wxString const& url, std::function<void(int, std::string const&)> const& callback)
{
    auto state = new State();
    state->callback = callback;
    state->client = shared_from_this();

    // Crack URI
    URL_COMPONENTS uc = {sizeof(URL_COMPONENTS)};
    uc.dwSchemeLength = DWORD(-1);
    uc.dwHostNameLength = DWORD(-1);
    uc.dwUrlPathLength = DWORD(-1);
    uc.dwExtraInfoLength = DWORD(-1);

    if (!WinHttpCrackUrl(url.wc_str(), static_cast<DWORD>(url.size()), 0, &uc))
    {
        Fail(state, "WinHttpCrackUrl", GetLastError());
        return;
    }

    std::wstring host(uc.lpszHostName, uc.dwHostNameLength);
    state->hConnect = WinHttpConnect(m_session, host.c_str(), uc.nPort, 0);

    if (state->hConnect == nullptr)
    {
        Fail(state, "WinHttpConnect", GetLastError());
        return;
    }

    state->hRequest = WinHttpOpenRequest(
        state->hConnect,
        L"GET",
        uc.lpszUrlPath,
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);

    if (state->hRequest == nullptr)
    {
        Fail(state, "WinHttpOpenRequest", GetLastError());
        return;
    }

    if (!WinHttpSendRequest(
            state->hRequest,
            WINHTTP_NO_ADDITIONAL_HEADERS,
            0,
            WINHTTP_NO_REQUEST_DATA,
            0,
            0,
            reinterpret_cast<DWORD_PTR>(state)))
    {
        Fail(state, "WinHttpSendRequest", GetLastError());
    }
}

void HttpClient::StatusCallbackProxy(HINTERNET, DWORD_PTR dwContext, DWORD dwInternetStatus, LPVOID lpStatusInformation, DWORD dwStatusInformationLength)
{
    State* state = reinterpret_cast<State*>(dwContext);

    switch (dwInternetStatus)
    {
    case WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE: {
        DWORD available = *static_cast<LPDWORD>(lpStatusInformation);

        if (available == 0)
        {
            Complete(state);
            break;
        }

        state->buffer.resize(available);

        if (!WinHttpReadData(state->hRequest, state->buffer.data(), available, nullptr))
        {
            Fail(state, "WinHttpReadData", GetLastError());
        }

        break;
    }

    case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE: {
        DWORD statusCode = 0;
        DWORD size = sizeof(statusCode);

        if (!WinHttpQueryHeaders(
                state->hRequest,
                WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX,
                &statusCode,
                &size,
                WINHTTP_NO_HEADER_INDEX))
        {
            Fail(state, "WinHttpQueryHeaders", GetLastError());
            break;
        }

        state->statusCode = static_cast<int>(statusCode);

        if (!WinHttpQueryDataAvailable(state->hRequest, nullptr))
        {
            Fail(state, "WinHttpQueryDataAvailable", GetLastError());
        }

        break;
    }

    case WINHTTP_CALLBACK_STATUS_READ_COMPLETE: {
        // Zero bytes read means the response has ended.
        if (dwStatusInformationLength == 0)
        {
            Complete(state);
            break;
        }

        state->response.append(state->buffer.data(), dwStatusInformationLength);

        if (!WinHttpQueryDataAvailable(state->hRequest, nullptr))
        {
            Fail(state, "WinHttpQueryDataAvailable", GetLastError());
        }

        break;
    }

    case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE: {
        if (!WinHttpReceiveResponse(state->hRequest, nullptr))
        {
            Fail(state, "WinHttpReceiveResponse", GetLastError());
        }

        break;
    }

    case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR: {
        auto result = static_cast<WINHTTP_ASYNC_RESULT*>(lpStatusInformation);
        Fail(state, "an async operation", result->dwError);
        break;
    }
    }
}
