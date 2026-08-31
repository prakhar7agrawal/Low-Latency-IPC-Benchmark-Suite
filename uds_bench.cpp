
#include "common/fd_role.hpp"

#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>

using namespace ipcbench;

int main(int argc, char** argv) {
    const auto a = parse_args(argc, argv);
    const double ticks_per_ns = calibrate_ticks_per_ns();

    int sv[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) < 0) {
        std::perror("socketpair");
        return 1;
    }

    const pid_t pid = ::fork();
    if (pid < 0) { std::perror("fork"); return 1; }
    if (pid == 0) {
        ::close(sv[0]);
        fd_producer_role(sv[1], a);
        ::close(sv[1]);
        std::_Exit(0);
    }
    ::close(sv[1]);
    const Stats s = fd_consumer_role(sv[0], a, ticks_per_ns);
    ::close(sv[0]);

    int status;
    ::waitpid(pid, &status, 0);

    print_stats_human(s, a.label);
    if (!a.csv.empty()) append_csv_row(a.csv, a.label, s);
    return 0;
}
