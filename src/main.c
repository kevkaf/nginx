#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <dirent.h>
#include <stdlib.h>

#include <sys/socket.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <arpa/inet.h>

#include "../include/config.h"
#include "../include/server.h"


volatile sig_atomic_t child_exited = 0;

// signal handlers
static void handle_signint(int sig) {
    (void)sig;
    shutdow_requested = 1;
}

static void handle_sigchld(int sig) {
    (void) sig;

    child_exited = 1;
}


static int find_config_file(const char* directory, const char* cfg_file, char* out_path, size_t out_size) {
    if (!directory || !out_path || !cfg_file) return -1;

    DIR* dir = opendir(directory);
    if (!dir) {
        perror("Failed to open directory\n");
        return -1;
    }

    struct dirent *entry;
    while((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, cfg_file) == 0) {
            int written = snprintf(out_path, out_size, "%s/%s", directory, cfg_file); 
            closedir(dir); 

            if (written < 0 || (size_t)written >= out_size) {
                fprintf(stderr, "Config path too long\n");
                return -1;
            }
            return 0;
        }
    }
    closedir(dir);
    return -1;
}

int main() {

    // find file - load config - parse config
    const char* dir = "..";
    const char* file = "nginx.conf";
    char full_path[1024];

    if (find_config_file(dir, file, full_path, sizeof(full_path)) < 0) {
        fprintf(stderr, "[Main process] Failed to find '%s' in %s dude\n", file, dir);
        return 1;
    }
    
    NgnixConfig cfg;
    if (config_load(&cfg, full_path) < 0) {
        fprintf(stderr, "[Main process] Failed to load config from '%s'\n", full_path);
        return 1;
    };


    // install signint
    struct sigaction sa_int;
    memset(&sa_int, 0, sizeof(sa_int));
    sa_int.sa_handler = handle_signint;
    sigemptyset(&sa_int.sa_mask);
    sa_int.sa_flags = 0;
    sigaction(SIGINT, &sa_int, NULL);

    // install sigchld for the master
    struct sigaction sa_chld;
    memset(&sa_chld, 0, sizeof(sa_chld));
    sa_chld.sa_handler = handle_sigchld;
    sigemptyset(&sa_chld.sa_mask);
    sa_chld.sa_flags = 0;
    sigaction(SIGCHLD, &sa_chld, NULL);


    // start server and manages child processes
    printf("Initializing socket...\n");
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket Failed");
        return 1;
    }

    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt Failed");
        close(server_fd);
        return -1;
    } 

    if (cfg.nservers < 1) {
        perror("[Main] No server to be use\n");
    }
    int port = cfg.servers[0].port;

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);

    if (bind(server_fd, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind Failed");
        close(server_fd);
        return 1;
    }

    printf("[Main]Bind succeded...\n");

    if (listen(server_fd, SOMAXCONN) < 0) {
        perror("listen Failed");
        close(server_fd);
        return 1;
    }

    printf("[Main] Server listening to PORT: %d\n", port);

    pid_t workers[cfg.workers];
    for (int i = 0; i < cfg.workers; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork failed");
            return 1;
        } else if (pid == 0) {
            worker_run(server_fd);
            _exit(EXIT_SUCCESS); 
        } else {
            workers[i] = pid;
        }
    }

    sigset_t block, orig;
    sigemptyset(&block);
    sigaddset(&block, SIGCHLD);
    sigaddset(&block, SIGINT);
    sigprocmask(SIG_BLOCK, &block, &orig);

    //supervised running processes
    while (!shutdow_requested) {
        while (!shutdow_requested && !child_exited)
            sigsuspend(&orig);

        if (child_exited && !shutdow_requested) {
            int status;
            child_exited = 0;
            pid_t dead_pid;

            while((dead_pid = waitpid(-1, &status, WNOHANG)) > 0) {
                printf("[Master] Process %d exited. Respawn...\n", dead_pid);
                for (int i = 0; i < cfg.workers; i++) {
                    if (workers[i] == dead_pid) {
                        pid_t new_pid = fork();
                        if (new_pid == 0) {
                            worker_run(server_fd);
                            _exit(EXIT_SUCCESS);
                        } else if (new_pid > 0) {
                            workers[i] = new_pid;
                        } else {
                            perror("fork Failed");
                            workers[i] = 0;
                        }
                        break;
                    }
                }
            }
        }
    }

    printf("[Master] Shutting down workers...\n");
    for (int i = 0; i < cfg.workers; i++) {
        if (workers[i] > 0) {
            kill(workers[i], SIGTERM);
        }
    }

    // Wait for all workers to finish exiting
    while(waitpid(-1, NULL, 0) > 0 || errno == EINTR) {

    }

    printf("\n[Main] All workers stopped. Exiting\n");
    close(server_fd);
    return 0;
}
