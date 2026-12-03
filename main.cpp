
#include <iostream>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/errno.h>
#include <linux/ptrace.h>
#include <sys/user.h>

int main(int argc, char* argv[]) {
    pid_t ch_pid = fork();
    if (ch_pid == 0) {
        // Tell parent to trace this process
        ptrace(static_cast<__ptrace_request>(PTRACE_TRACEME), getpid(), nullptr, nullptr);
        raise(SIGSTOP); // stop myself so the parent can start tracing
        char *args[] = {(char *) "./short-loop", nullptr};
        execvp(args[0], args);
        perror("execvp");
        _exit(1);
    } else if (ch_pid > 0) {
        struct user_regs_struct regs;
        int status;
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
            std::cout << std::hex << regs.rip << std::endl;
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
        std::cout << "From Parent" << std::endl;
    } else {
        perror("fork");
        return 1;
    }
    return 0;
}

