
#include <iostream>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/errno.h>
#include <linux/ptrace.h>
#include <sys/user.h>
#include <string>
#include <cstdlib>
#include <vector>

bool fifo(std::vector<unsigned long>& pages, unsigned long page_num, int page_allocation) {
    for (unsigned long page : pages) {
        if (page == page_num)
            return false;
    }
    if (pages.size() >= page_allocation)
        pages.erase(pages.begin());
    pages.push_back(page_num);
    return true;
}

int main(int argc, char* argv[]) {
    std::string policy = "fifo";
    int page_allocation = 10;
    bool verbose = false;
    bool quiet = false;
    int i = 1;
    // Parse vmtrace arguments
    while (i < argc) {
        std::string arg = argv[i];
        if (arg == "-p" && i + 1 < argc) {
            policy = argv[i + 1];
            i += 2;
        } else if (arg == "-n" && i + 1 < argc) {
            page_allocation = atoi(argv[i + 1]);
            i += 2;
        } else if (arg == "-v") {
            verbose = true;
            i++;
        } else if (arg == "-q") {
            quiet = true;
            i++;
        } else {
            break;
        }
    }
    if (policy != "fifo" && policy != "lru" && policy != "clock" && policy != "lfu") {
        std::cerr << "Invalid page replacement policy" << std::endl;
        return 1;
    }
    pid_t ch_pid = fork();
    if (ch_pid == 0) {
        // Tell parent to trace this process
        ptrace(static_cast<__ptrace_request>(PTRACE_TRACEME), getpid(), nullptr, nullptr);
        raise(SIGSTOP); // stop myself so the parent can start tracing
        execvp(argv[i], &argv[i]);
        perror("execvp");
        _exit(1);
    } else if (ch_pid > 0) {
        struct user_regs_struct regs;
        int status;
        unsigned long last_page = 0;
        unsigned long ref_count = 0;
        unsigned long page_faults = 0;
        std::vector<unsigned long> pages;
        // Wait for the child to stop before starting to trace its instructions
        if (waitpid(ch_pid, &status, 0) == -1) {
            perror("waitpid");
            return 1;
        }
        while(WIFSTOPPED(status)) {
            // Get the current instruction address
            if (ptrace((__ptrace_request) PTRACE_GETREGS, ch_pid, nullptr, &regs) == -1) {
                perror("PTRACE_GETREGS");
                break;
            }
            unsigned long page_num = regs.rip >> PAGE_SHIFT;
            ref_count++;
            if (policy == "fifo") {
                if (fifo(pages, page_num, page_allocation))
                    page_faults++;
            }
            if (!quiet) {
                if (ref_count == 1 || page_num != last_page) {
                    std::cout << std::hex << regs.rip << " Page: " << page_num << std::endl;
                } else if (verbose) {
                    std::cout << std::hex << regs.rip << std::endl;
                }
            }
            last_page = page_num;
            // Continue tracing to the next instruction
            if (ptrace((__ptrace_request) PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr) == -1) {
                perror("PTRACE_SINGLESTEP");
                break;
            }
            if (waitpid(ch_pid, &status, 0) == -1) {
                perror("waitpid");
                break;
            }
        }
        std::cout << std::dec << "Page Allocation: " << page_allocation
                  << ", RefCount: " << ref_count
                  << ", Page Faults: " << page_faults << std::endl;
    } else {
        perror("fork");
        return 1;
    }
    return 0;
}

