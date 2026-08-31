#include "common/fd_role.hpp"

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>

using namespace ipcbench;

int main(int argc, char** argv) {
    const auto a = parse_args(argc, argv);
    const double ticks_per_ns = calibrate_ticks_per_ns();

    int pipefd[2];
    if (::pipe(pipefd) < 0) { std::perror("pipe"); return 1; }

    const pid_t pid = ::fork();
    if (pid < 0) { std::perror("fork"); return 1; }
    if (pid == 0) {
        // Child = producer. Close the read end; we only write.
        ::close(pipefd[0]);
        fd_producer_role(pipefd[1], a);
        ::close(pipefd[1]);
        std::_Exit(0);
    }
    // Parent = consumer. Close the write end; we only read.
    ::close(pipefd[1]);
    const Stats s = fd_consumer_role(pipefd[0], a, ticks_per_ns);
    ::close(pipefd[0]);

    int status;
    ::waitpid(pid, &status, 0);

    print_stats_human(s, a.label);
    if (!a.csv.empty()) append_csv_row(a.csv, a.label, s);
    return 0;
}
