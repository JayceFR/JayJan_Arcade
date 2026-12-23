#include "http.hpp"

#include <cctype>

namespace net::http {

namespace {

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

// Cuts the next line (without its "\r\n") off the front of `text`.
std::string_view take_line(std::string_view& text) {
    const auto end = text.find("\r\n");
    if (end == std::string_view::npos) {
        const auto line = text;
        text = {};
        return line;
    }
    const auto line = text.substr(0, end);
    text.remove_prefix(end + 2);
    return line;
}

}  // namespace

std::string to_lower(std::string_view text) {
    std::string out(text);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string Request::header(const std::string& lower_name) const {
    const auto it = headers.find(lower_name);
    return it == headers.end() ? "" : it->second;
}

std::optional<Request> parse_request(std::string_view text) {
    Request req;

    // Request line: "GET /path?query HTTP/1.1"
    const std::string_view line = take_line(text);
    const auto sp1 = line.find(' ');
    if (sp1 == std::string_view::npos) return std::nullopt;
    const auto sp2 = line.find(' ', sp1 + 1);
    if (sp2 == std::string_view::npos) return std::nullopt;

    req.method = line.substr(0, sp1);
    const std::string_view target = line.substr(sp1 + 1, sp2 - sp1 - 1);
    req.path = target.substr(0, target.find('?'));  // drop "?query"
    req.version = line.substr(sp2 + 1);
    if (req.method.empty() || req.path.empty() || !req.version.starts_with("HTTP/")) {
        return std::nullopt;
    }

    // Headers: "Name: value" until the blank line.
    while (!text.empty()) {
        const std::string_view header_line = take_line(text);
        if (header_line.empty()) break;
        const auto colon = header_line.find(':');
        if (colon == std::string_view::npos) return std::nullopt;
        req.headers[to_lower(trim(header_line.substr(0, colon)))] =
            std::string(trim(header_line.substr(colon + 1)));
    }
    return req;
}

std::string make_response(int status, std::string_view reason, std::string_view content_type,
                          std::string_view body) {
    std::string out = "HTTP/1.1 " + std::to_string(status) + " " + std::string(reason) + "\r\n";
    out += "Content-Type: " + std::string(content_type) + "\r\n";
    out += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    out += "Cache-Control: no-store\r\n";  // phones always fetch the latest page
    out += "Connection: close\r\n";
    out += "\r\n";
    out += body;
    return out;
}

}  // namespace net::http
