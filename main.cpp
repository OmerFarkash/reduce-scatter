#include <iostream>
#include <vector>
#include <string>
#include <fstream>
#include <cstdlib>
#include <unistd.h>
#include <sys/wait.h>
#include <getopt.h>
#include "worker.hpp"

int main(int argc, char** argv) {
    int n = 4;
    size_t size = 1024;
    int seed = 42;
    std::string dump_file = "";

    struct option long_options[] = {
        {"nodes", required_argument, 0, 'n'},
        {"size", required_argument, 0, 's'},
        {"seed", required_argument, 0, 'k'},
        {"dump", required_argument, 0, 'd'},
        {0, 0, 0, 0}
    };

    int opt;
    int option_index = 0;
    while ((opt = getopt_long(argc, argv, "n:s:k:d:", long_options, &option_index)) != -1) {
        switch (opt) {
            case 'n': n = std::atoi(optarg); break;
            case 's': size = std::stoull(optarg); break;
            case 'k': seed = std::atoi(optarg); break;
            case 'd': dump_file = optarg; break;
            default:
                std::cerr << "Usage: ./reduce_scatter --nodes N --size S [--seed K] [--dump FILE]\n";
                exit(EXIT_FAILURE);
        }
    }

    std::vector<pid_t> pids;
    for (int i = 0; i < n; ++i) {
        pid_t pid = fork();
        if (pid < 0) {
            std::cerr << "Fork failed\n";
            exit(EXIT_FAILURE);
        } else if (pid == 0) {
            auto result = run_worker(i, n, size, seed);
            if (i == 0 && !dump_file.empty()) {
                std::ofstream out(dump_file);
                for (float val : result) {
                    out << val << "\n";
                }
            }
            exit(EXIT_SUCCESS);
        } else {
            pids.push_back(pid);
        }
    }

    bool success = true;
    for (int i = 0; i < n; ++i) {
        int status;
        waitpid(pids[i], &status, 0);
        if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
            success = false;
        }
    }

    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}
