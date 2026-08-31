
#include "common/fd_role.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>

using namespace ipcbench;

static void enable_nodelay(int fd) {
    int on = 1;
    if (::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on)) < 0) {
        std::perror("setsockopt(TCP_NODELAY)");
    }
}

int main(int argc, char** argv) {
    const auto a = parse_args(argc, argv);
    const double ticks_per_ns = calibrate_ticks_per_ns();

    // Parent: listen on 127.0.0.1:<ephemeral port>.
    int listen_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) { std::perror("socket"); return 1; }
    int on = 1;
    ::setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));

    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port        = 0;
    if (::bind(listen_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        std::perror("bind"); return 1;
    }
    if (::listen(listen_fd, 1) < 0) { std::perror("listen"); return 1; }

    // Read back what port the kernel gave us.
    socklen_t alen = sizeof(addr);
    if (::getsockname(listen_fd, reinterpret_cast<sockaddr*>(&addr), &alen) < 0) {
        std::perror("getsockname"); return 1;
    }
    const uint16_t port = ntohs(addr.sin_port);

    const pid_t pid = ::fork();
    if (pid < 0) { std::perror("fork"); return 1; }
    if (pid == 0) {
        // Child = producer. Doesn't need the listen fd; opens its own connect fd.
        ::close(listen_fd);
        int cfd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (cfd < 0) { std::perror("socket"); std::_Exit(1); }
        sockaddr_in ca{};
        ca.sin_family      = AF_INET;
        ca.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        ca.sin_port        = htons(port);
        if (::connect(cfd, reinterpret_cast<sockaddr*>(&ca), sizeof(ca)) < 0) {
            std::perror("connect"); std::_Exit(1);
        }
        enable_nodelay(cfd);
        fd_producer_role(cfd, a);
        ::close(cfd);
        std::_Exit(0);
    }

    // Parent = consumer. Accept the child's connection.
    int cfd = ::accept(listen_fd, nullptr, nullptr);
    if (cfd < 0) { std::perror("accept"); return 1; }
    ::close(listen_fd);
    enable_nodelay(cfd);

    const Stats s = fd_consumer_role(cfd, a, ticks_per_ns);
    ::close(cfd);

    int status;
    ::waitpid(pid, &status, 0);

    print_stats_human(s, a.label);
    if (!a.csv.empty()) append_csv_row(a.csv, a.label, s);
    return 0;
}
