#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <stdlib.h>

#include "../include/config.h"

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
    if (config_load(&cfg, file) < 0) {
        fprintf(stderr, "[Main process] Failed to load config from '%s'\n", file);
        return 1;
    };


    // start server and manages child process and handle signals properly

}
