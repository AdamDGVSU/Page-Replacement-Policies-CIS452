#include <iostream>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <sys/errno.h>
#include <linux/ptrace.h>
#include <cstring>
#include <cstdlib>
#include <deque>
#include <vector>
#include <tuple>

class FifoPolicy {
    private:
        std::deque<long> pages;
        int max, faults;
    public:
        FifoPolicy(int queue_size){
            max = queue_size;
            faults = 0;
        }

        //Check if the page is in the queue, if not page fault it
        int checkPage(long page){
            for(int i = 0; i < pages.size(); i++){
                if(pages.at(i) == page)
                    return faults;
            }
            if(pages.size() < max){
                pages.push_back(page);
                faults++;
            }else{
                pages.pop_front();
                pages.push_back(page);
                faults++;
            }
            return faults;
        }

};

class LruPolicy {
    private:
        std::vector<long> pages;
        int max, faults;
    public:
        LruPolicy(int vector_size){
            max = vector_size;
            faults = 0;
        }

        //Check if the page is in the queue, if not page fault it, removes lru page
        int checkPage(long page){
            for(int i = 0; i < pages.size(); i++){
                if(pages.at(i) == page){
                    pages.erase(pages.begin() + i);
                    pages.push_back(page);
                    return faults;
                }
            }
            if(pages.size() < max){
                pages.push_back(page);
                faults++;
            }else{
                pages.erase(pages.begin());
                pages.push_back(page);
                faults++;
            }
            return faults;
        }
};

int main(int argc, char* argv[]) {
    //Command line parsing
    bool no_policy = true;
    bool verbose = false;
    bool quiet = false;
    int command_index = 0;
    int max_pages = 10;
    int policy = 0; //fifo=1, lru=2; clock=3; lfu=4
    for(int i = 1; i < argc; i++){
        if(*(argv[i]) == '-'){    //I feel so big brain for using this to check if the first char is a -
            if(std::strcmp(argv[i], "-p") == 0 && i < (argc-1)){
                char* str = argv[i+1];
                if(std::strcmp(str, "fifo") == 0){
                    policy = 1; no_policy = false;
                }else if(std::strcmp(str, "lru") == 0){
                    policy = 2; no_policy = false;
                }else if(std::strcmp(str, "clock") == 0){
                    policy = 3; no_policy = false;
                }else if(std::strcmp(str, "lfu") == 0){
                    policy = 4; no_policy = false;
                }
                i++;
            }else if(std::strcmp(argv[i], "-n") == 0 && i < (argc-1)){
                max_pages = std::atoi(argv[i+1]);
                i++;
            }else if(std::strcmp(argv[i], "-v") == 0){
                verbose = true;
            }else if(std::strcmp(argv[i], "-q") == 0){
                quiet = true;
            }else{
                std::printf("Argument Error: Malformed Token\n");
                return 1;
            }
        }else{
            command_index = i;
            break;
        }
    }
    if(no_policy){
        std::printf("Argument Error: Missing or Invalid Policy\n");
        return 1;
    }
    if(command_index == 0){
        std::printf("Argument Error: No Command\n");
        return 1;
    }
    std::printf("Policy: %d, Pages: %d, Command: %s\n", policy, max_pages, argv[command_index]);
    pid_t ch_pid = fork();
    if (ch_pid == 0) {
        // Tell parent to trace this process
        ptrace(static_cast<__ptrace_request>(PTRACE_TRACEME), getpid(), nullptr, nullptr);
        raise(SIGSTOP); // stop myself so the parent can start tracing
        execvp(argv[command_index], &argv[command_index]);
    } else {
        user_regs_struct user_regs;
        // Wait for the child to stop before starting to trace its system calls
        wait(nullptr);
        perror("After first wait in parent");
        //Don't trace the execvp memory stuff
        ptrace((__ptrace_request) PTRACE_CONT, ch_pid, nullptr, nullptr);
        wait(nullptr);
        ptrace((__ptrace_request) PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr);
        perror("After PTRACE_SINGLESTEP");
        int status;
        int mref = 1;
        int page_faults;
        FifoPolicy fifo(max_pages);
        LruPolicy lru(max_pages);
        while(true) {
            pid_t who = wait(&status);
            if(WIFEXITED(status))
                break;
            if (errno)
                perror("After parent wait in loop");
            if (who == -1 || errno) break;
            ptrace((__ptrace_request) PTRACE_GETREGS, ch_pid, sizeof(user_regs), &user_regs);
            if (policy == 1){
                page_faults = fifo.checkPage(user_regs.rip >> PAGE_SHIFT);
                std::printf("[%d/%d] at %llx\n", mref, page_faults, user_regs.rip);
            }else if(policy == 2){
                page_faults = lru.checkPage(user_regs.rip >> PAGE_SHIFT);
                std::printf("[%d/%d] at %llx\n", mref, page_faults, user_regs.rip);
            }else{
                std::printf("Virtual Memory Address: 0x%llx\tPage Number: %llu\n", user_regs.rip, (user_regs.rip >> PAGE_SHIFT));
            }
            if (errno)
                perror("After GET_REGS");
            mref++;
            ptrace((__ptrace_request) PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr);
        }
        std::printf("Page Allocation: %d, RefCount: %d, Page Faults: %d (%%%.4f)\n", max_pages, mref, page_faults, ((double)page_faults/(double)mref)*100);
    }
    return 0;
}

