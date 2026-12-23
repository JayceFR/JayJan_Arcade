#include "websocket.hpp"

#include <bit>
#include <vector>

namespace net::ws {

// --- SHA-1 (RFC 3174) --------------------------------------------------------
// Only used for the handshake. SHA-1 is broken for security, but the
// WebSocket spec requires it here and that's fine.
std::array<std::uint8_t, 20> sha1(std::string_view data) {
    std::uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};

    // Padding: message, 0x80, zeros, then the length in bits as a 64-bit
    // big-endian number, so the total is a multiple of 64 bytes.
    std::vector<std::uint8_t> msg(data.begin(), data.end());
    const std::uint64_t bit_length = static_cast<std::uint64_t>(data.size()) * 8;
    msg.push_back(0x80);
    while (msg.size() % 64 != 56) msg.push_back(0);
    for (int i = 7; i >= 0; --i) msg.push_back(static_cast<std::uint8_t>(bit_length >> (i * 8)));

    // Process each 64-byte chunk.
    for (std::size_t chunk = 0; chunk < msg.size(); chunk += 64) {
        std::uint32_t w[80];
        for (int i = 0; i < 16; ++i) {
            const std::uint8_t* p = &msg[chunk + 4 * i];
            w[i] = (std::uint32_t{p[0]} << 24) | (std::uint32_t{p[1]} << 16) |
                   (std::uint32_t{p[2]} << 8) | std::uint32_t{p[3]};
        }
        for (int i = 16; i < 80; ++i) {
            w[i] = std::rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }

        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            std::uint32_t f, k;
            if (i < 20) {
                f = (b & c) | (~b & d);
                k = 0x5A827999;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDC;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6;
            }
            const std::uint32_t temp = std::rotl(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = std::rotl(b, 30);
            b = a;
            a = temp;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
    }

    std::array<std::uint8_t, 20> digest{};
    for (int i = 0; i < 5; ++i) {
        digest[4 * i + 0] = static_cast<std::uint8_t>(h[i] >> 24);
        digest[4 * i + 1] = static_cast<std::uint8_t>(h[i] >> 16);
        digest[4 * i + 2] = static_cast<std::uint8_t>(h[i] >> 8);
        digest[4 * i + 3] = static_cast<std::uint8_t>(h[i]);
    }
    return digest;
}

// --- base64 (RFC 4648) -------------------------------------------------------
// Every 3 bytes (24 bits) become 4 characters of 6 bits each; '=' pads the end.
std::string base64_encode(std::span<const std::uint8_t> data) {
    static constexpr char kTable[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);

    std::size_t i = 0;
    for (; i + 3 <= data.size(); i += 3) {
        const std::uint32_t n = (std::uint32_t{data[i]} << 16) |
                                (std::uint32_t{data[i + 1]} << 8) | std::uint32_t{data[i + 2]};
        out += kTable[(n >> 18) & 63];
        out += kTable[(n >> 12) & 63];
        out += kTable[(n >> 6) & 63];
        out += kTable[n & 63];
    }

    const std::size_t rest = data.size() - i;
    if (rest == 1) {
        const std::uint32_t n = std::uint32_t{data[i]} << 16;
        out += kTable[(n >> 18) & 63];
        out += kTable[(n >> 12) & 63];
        out += "==";
    } else if (rest == 2) {
        const std::uint32_t n = (std::uint32_t{data[i]} << 16) | (std::uint32_t{data[i + 1]} << 8);
        out += kTable[(n >> 18) & 63];
        out += kTable[(n >> 12) & 63];
        out += kTable[(n >> 6) & 63];
        out += '=';
    }
    return out;
}

// --- Handshake ---------------------------------------------------------------

std::string accept_key(std::string_view client_key) {
    static constexpr std::string_view kMagic = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    const auto digest = sha1(std::string(client_key) + std::string(kMagic));
    return base64_encode(digest);
}

std::string handshake_response(std::string_view client_key) {
    return "HTTP/1.1 101 Switching Protocols\r\n"
           "Upgrade: websocket\r\n"
           "Connection: Upgrade\r\n"
           "Sec-WebSocket-Accept: " +
           accept_key(client_key) + "\r\n\r\n";
}

// --- Frames ------------------------------------------------------------------
//
//  byte 0:  FIN(1) RSV(3) OPCODE(4)
//  byte 1:  MASK(1) LEN(7)       LEN 126 -> next 2 bytes are the length
//                                LEN 127 -> next 8 bytes are the length
//  then:    4-byte masking key (browser -> server only)
//  then:    payload, each byte XORed with mask[i % 4]

ParseResult parse_client_frame(std::span<const std::uint8_t> bytes, std::size_t max_payload) {
    ParseResult result;  // status starts as NeedMore
    if (bytes.size() < 2) return result;

    if (bytes[0] & 0x70) {  // RSV bits: only used by extensions, which we never agree to
        result.status = ParseStatus::Error;
        return result;
    }
    const bool fin = bytes[0] & 0x80;
    const auto opcode = static_cast<Opcode>(bytes[0] & 0x0F);
    const bool masked = bytes[1] & 0x80;
    if (!masked) {  // browsers MUST mask their frames
        result.status = ParseStatus::Error;
        return result;
    }

    std::uint64_t length = bytes[1] & 0x7F;
    std::size_t pos = 2;
    if (length == 126) {
        if (bytes.size() < 4) return result;
        length = (std::uint64_t{bytes[2]} << 8) | std::uint64_t{bytes[3]};
        pos = 4;
    } else if (length == 127) {
        if (bytes.size() < 10) return result;
        length = 0;
        for (int i = 0; i < 8; ++i) length = (length << 8) | bytes[2 + i];
        pos = 10;
    }

    if (length > max_payload) {  // don't let a client make us allocate gigabytes
        result.status = ParseStatus::Error;
        return result;
    }
    if (bytes.size() < pos + 4 + length) return result;  // frame not complete yet

    const std::uint8_t* mask = &bytes[pos];
    pos += 4;

    result.frame.fin = fin;
    result.frame.opcode = opcode;
    result.frame.payload.resize(length);
    for (std::size_t i = 0; i < length; ++i) {
        result.frame.payload[i] = static_cast<char>(bytes[pos + i] ^ mask[i % 4]);
    }
    result.consumed = pos + length;
    result.status = ParseStatus::Ok;
    return result;
}

std::string make_frame(Opcode opcode, std::string_view payload) {
    std::string out;
    out += static_cast<char>(0x80 | static_cast<std::uint8_t>(opcode));  // FIN + opcode

    const std::uint64_t size = payload.size();
    if (size < 126) {
        out += static_cast<char>(size);
    } else if (size <= 0xFFFF) {
        out += static_cast<char>(126);
        out += static_cast<char>((size >> 8) & 0xFF);
        out += static_cast<char>(size & 0xFF);
    } else {
        out += static_cast<char>(127);
        for (int i = 7; i >= 0; --i) out += static_cast<char>((size >> (8 * i)) & 0xFF);
    }
    out += payload;
    return out;
}

}  // namespace net::ws
