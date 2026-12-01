#include <iostream>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <sys/errno.h>
#include <linux/ptrace.h>

int main(int argc, char* argv[]) {
    pid_t ch_pid = fork();
    if (ch_pid == 0) {
        // Tell parent to trace this process
        ptrace(static_cast<__ptrace_request>(PTRACE_TRACEME), getpid(), nullptr, nullptr);
        raise(SIGSTOP); // stop myself so the parent can start tracing
        char *args[] = {(char *)"./short-loop", NULL};
        execvp(args[0], args);
    } else {
        user_regs_struct user_regs;
        // Wait for the child to stop before starting to trace its system calls
        wait(nullptr);
        perror("After first wait in parent");
        // Don't trace the execvp memory stuff
        ptrace((__ptrace_request) PTRACE_CONT, ch_pid, nullptr, nullptr);
        wait(nullptr);
        ptrace((__ptrace_request) PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr);
        perror("After PTRACE_SINGLESTEP");
        int status;
        while(true) {
            pid_t who = wait(&status);
            if (WIFEXITED(status))
                break;
            if (errno)
                perror("After parent wait in loop");
            if (who == -1 || errno) break;
            ptrace((__ptrace_request) PTRACE_GETREGS, ch_pid, sizeof(user_regs), &user_regs);
            std::printf("Virtual Memory Address: 0x%llx\tPage Number: %llu\n", user_regs.rip, (user_regs.rip >> PAGE_SHIFT));
            if (errno)
                perror("After GET_REGS");
            ptrace((__ptrace_request) PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr);
        }
        std::cout << "From Parent" << std::endl;
    }
    return 0;
}

