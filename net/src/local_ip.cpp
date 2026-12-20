// Linux-specific helper: find the LAN IP so we can show "join at http://..."
// on screen. Not part of the exercises, just plumbing.
#include "net/server.hpp"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>

#include <string>

namespace net {

std::string local_ipv4() {
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) return "127.0.0.1";

    std::string result = "127.0.0.1";
    for (ifaddrs* it = list; it != nullptr; it = it->ifa_next) {
        if (it->ifa_addr == nullptr || it->ifa_addr->sa_family != AF_INET) continue;

        auto* addr = reinterpret_cast<sockaddr_in*>(it->ifa_addr);
        char buf[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &addr->sin_addr, buf, sizeof(buf));
        std::string ip = buf;

        if (ip.starts_with("127.")) continue;      // loopback
        if (ip.starts_with("172.17.")) continue;   // docker bridge
        result = ip;
        break;
    }
    freeifaddrs(list);
    return result;
}

}  // namespace net
