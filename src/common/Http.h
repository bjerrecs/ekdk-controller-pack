#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>
#pragma comment(lib, "winhttp.lib")

namespace ekdk {
// HTTPS only; never forwards credentials, cookies, or authorization across redirects.
inline std::string HttpGet(const std::wstring& url, size_t maxBytes = 4 * 1024 * 1024, const wchar_t* agent = L"EKDKReference/1") {
    using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    Handle session(WinHttpOpen(agent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), WinHttpCloseHandle);
    if (!session) throw std::runtime_error("HTTP session failed");
    WinHttpSetTimeouts(session.get(), 2000, 2000, 3000, 3000);
    std::wstring current = url;
    for (unsigned redirect = 0; redirect <= 4; ++redirect) {
        if (std::chrono::steady_clock::now() >= deadline) throw std::runtime_error("HTTP deadline");
        URL_COMPONENTS parts{}; parts.dwStructSize = sizeof(parts);
        parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength =
            parts.dwUserNameLength = parts.dwPasswordLength = static_cast<DWORD>(-1);
        if (!WinHttpCrackUrl(current.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS ||
            parts.dwUserNameLength || parts.dwPasswordLength || !parts.dwHostNameLength)
            throw std::runtime_error("Invalid HTTPS URL");
        std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
        std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
        path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
        if (path.empty()) path = L"/";
        Handle connection(WinHttpConnect(session.get(), host.c_str(), parts.nPort, 0), WinHttpCloseHandle);
        Handle request(connection ? WinHttpOpenRequest(connection.get(), L"GET", path.c_str(), nullptr,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr, WinHttpCloseHandle);
        DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
        if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)) ||
            !WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.get(), nullptr)) throw std::runtime_error("HTTP request failed");
        DWORD status = 0, length = sizeof(status);
        if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            nullptr, &status, &length, nullptr)) throw std::runtime_error("HTTP status missing");
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            wchar_t location[8192]{}; length = sizeof(location);
            if (redirect == 4 || !WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_LOCATION, nullptr,
                location, &length, nullptr)) throw std::runtime_error("HTTP redirect rejected");
            current = location; // Relative redirects deliberately rejected by HTTPS validation.
            continue;
        }
        if (status != 200) throw std::runtime_error("HTTP non-success status");
        std::string result;
        char buffer[16384]; DWORD read = 0;
        do {
            if (std::chrono::steady_clock::now() >= deadline) throw std::runtime_error("HTTP deadline");
            if (!WinHttpReadData(request.get(), buffer, sizeof(buffer), &read)) throw std::runtime_error("HTTP read failed");
            if (read > maxBytes - result.size()) throw std::runtime_error("HTTP response too large");
            result.append(buffer, read);
        } while (read);
        return result;
    }
    throw std::runtime_error("HTTP redirect limit");
}
}
