#pragma once
// Minimal HTTP/1.1: just enough to serve the controller page and recognise a
// WebSocket upgrade request. Pure functions, no networking, easy to test.

#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace net::http {

struct Request {
    std::string method;   // "GET"
    std::string path;     // "/index.html" (query string removed)
    std::string version;  // "HTTP/1.1"
    std::map<std::string, std::string> headers;  // names stored lower-case

    // Header value, or "" if missing. `lower_name` must be lower-case.
    std::string header(const std::string& lower_name) const;
};

// Parses the request line + headers (everything up to and including the
// blank line). Returns std::nullopt if it's malformed.
std::optional<Request> parse_request(std::string_view text);

// Builds a complete response with Content-Length and "Connection: close".
std::string make_response(int status, std::string_view reason, std::string_view content_type,
                          std::string_view body);

std::string to_lower(std::string_view text);

}  // namespace net::http
