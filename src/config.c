#include "../include/config.h"


// HELPER FINCTIONS
//
static int is_single_token(const char *args) {
    if (!args || *args == '\0') return 0;
    for (; *args; args++) {
        if (isspace((unsigned char)* args)) return 0;
    }
    return 1;
};

static void skip_ws_and_comment(char** str) {
    char* p = *str;
    for (;;) {
        while(*p && isspace((unsigned char)*p)) p++;
        if (*p != '#') break;
        while(*p && *p != '\n') p++;
    }
    *str = p;
};

static int convert_to_int(char* str, int lo, int high, int* out) {
    if (!str || *str == '\0' || !out) return -1;

    char* endptr;
    errno = 0;

    long val = strtol(str, &endptr, 10);

    if (endptr == str || *endptr != '\0' || errno == ERANGE || val < lo  || val > high) {
        fprintf(stderr, "Invalid integer conversion\n");
        return -1;
    }

    *out = (int)val;
    return 0;
}

static int copy_str(char* dest, char* src, size_t len) {
    if (!dest || !src || len == 0) return -1;
    size_t n = strlen(src);
    if (n >= len) return -1;
    memcpy(dest, src, n + 1);
    return 0;
}

static int parse_proxy_pass(Location* loc, char* url) {
    if (strncmp(url, "http://", 7) != 0) {
        fprintf(stderr, "Config: Unacceptable proxy_pass\n");        
        return -1;
    }

    char* rest = url + 7;
    if (strchr(rest, '/')) {
        fprintf(stderr, "Config: proxy_pass with path is not supported\n");
        return -1;
    }

    char* colon = strchr(rest, ':');
    if (!colon || colon == rest || colon[1] == '\0') {
        fprintf(stderr, "Config: proxy_pass requires 'host:port'\n");
        return -1;
    };

    size_t host_len = colon ? (size_t)(colon - rest) : strlen(rest);
    if (host_len == 0 || host_len >= sizeof(loc->upstream_host)) {
        fprintf(stderr, "Config: bad host in proxy_pass\n");
        return -1;
    }
    memcpy(loc->upstream_host, rest, host_len);
    loc->upstream_host[host_len] = '\0';

    int port = 0;
    if (convert_to_int(colon + 1, 1, 65535, &port) != 0 || port <= 0 || port > 65535) {
        fprintf(stderr, "Config: invalid upstream port\n");
        return -1;
    };
    loc->upstream_port = port;
    return 0; 
};

static int parse_directive(char** p, char** name, char** args) {
    skip_ws_and_comment(p);

    char* start = *p;
    if (*start == '\0') return 0;

    char* term = strpbrk(start, ";{}");
    if (!term) {
        fprintf(stderr, "Config: Missing ';', '{', or '}'\n");
        return -1;
    }

    int result = (unsigned char)*term;
    *term = '\0';
    *p = term + 1;

    char* end = start + strlen(start);
    while (end > start && isspace((unsigned char)end[-1])) {
        *--end = '\0';
    }

    if (*start == '\0') {
        if (result == '}') {
            *name = start;
            *args = start;
            return '}';
        }
        fprintf(stderr, "Config: empty directive before '%c'\n", result);
        return -1;
    }

    char* sp = start;
    while (*sp && !isspace((unsigned char)*sp)) sp++;
    if (*sp) {
        *sp++ = '\0';
        while (*sp && isspace((unsigned char)*sp)) sp++;
    }

    *name = start;
    *args = sp;

    return result;
}

static int parse_location(char** buff, ServerBlock* s, char* prefix) {
    if (s->nlocations >= MAX_LOCATIONS) {
        fprintf(stderr, "Config: too many locations(max: %d)\n", MAX_LOCATIONS);
        return -1;
    }
    Location* loc = &s->locations[s->nlocations];
    memset(loc, 0, sizeof(&loc));

    if (copy_str(loc->prefix, prefix, sizeof(loc->prefix))) {
        fprintf(stderr, "Config: location prefix too long\n");
        return -1;
    }
    for (;;) {
        char* name, *args;
        int term = parse_directive(buff, &name, &args);

        if (term == '}') {
            if (loc->type == LOC_NONE) {
                fprintf(stderr, "Config: location '%s' needs 'root' or 'proxy_pass'\n", loc->prefix);
                return -1;
            }
            s->nlocations++;
            return 0;
        };
        if (term == ';') {
            if (strcmp(name, "root") == 0) {
                if (!is_single_token(args) || copy_str(loc->root, args, sizeof(loc->root)) != 0) {
                    fprintf(stderr, "Config: root path too long\n");
                    return -1;
                }
                loc->type = LOC_STATIC;
            } else if (strcmp(name, "proxy_pass") == 0) {
                if (!is_single_token(args) || parse_proxy_pass(loc, args) != 0) {
                    return -1;
                }
                loc->type = LOC_PROXY;
            } else {
                fprintf(stderr, "Config: unknown directive '%s' in location\n", name);
                return -1;
            }
            continue;
        }

        if (term == '{')
            fprintf(stderr, "config: nested block '%s' not allowed in location\n", name);
        else if (term == 0)
            fprintf(stderr, "config: unexpected end of file inside location '%s' (missing '}')\n", loc->prefix);
        return -1;
    }
};


static int parse_server(ServerBlock* s, char** buf) {
    for (;;) {
        char* name, *args;
        int term = parse_directive(buf, &name, &args);
        if (term < 0) return -1; 

        if (term == 0) {
            fprintf(stderr, "Config: unexpected end of file inside server block. Missing '}'\n");
            return -1;
        }

        if (term == ';') {
            if (strcmp(name, "name") == 0) {
                if (copy_str(s->name, args, sizeof(s->name)) != 0) return -1;;
            }

            if (strcmp(name, "listen") == 0) {
                if (convert_to_int(args, 1, 65536, &s->port) < 0) return -1;
            }

            if (strcmp(name, "root") == 0) {
                if (copy_str(s->root, args, sizeof(s->root)) != 0) return -1;
            }
            continue;
        }

        if (term == '{') {
            if (strcmp(name, "location") != 0 && !is_single_token(args)) {
                fprintf(stderr, "Config: expected 'location <prefix> {' \n");
                return -1;
            }
            if (parse_location(buf, s, args) != 0) return -1;

            continue;
        }

        if (term == '}') {
            return 0;
        }

    }
};

int parse_config(NgnixConfig *cfg, char* buf) {
    memset(cfg, 0, sizeof(*cfg));

    for(;;) {
        char* name;
        char* args;
        int term = parse_directive(&buf, &name, &args);

        if (term == 0) break;
        if (term < 0) return -1;

        if (term == '}') {
            return 0;
        }
        if (term == ';') {
            if (strcmp(name, "worker_processes") == 0) {
                if (convert_to_int(args, 1, 64, &cfg->workers) < 0) return -1;
            }else {
                fprintf(stderr, "Config: Unkown directive at the top\n");
                return -1;
            }

            continue;
        } else {
            if (strcmp(name, "server") != 0 || *args != '\0') {
                fprintf(stderr, "Config: Expected 'server' but got '%s'\n", name);
                return -1;
            }
            if (cfg->nservers >= MAX_SERVERS) {
                fprintf(stderr, "Maximun number of servers has been reached\n");
                return -1;
            }
            ServerBlock* s = &cfg->servers[cfg->nservers];
            if (parse_server(s, &buf) < 0) return -1;
            cfg->nservers++;

            if (cfg->nservers == 0) {
                fprintf(stderr, "Config; no server block defined\n");
                return -1;
            }
        } 
    }
    return 0;
};


int config_load(NgnixConfig* cfg, const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return -1;

    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -1;
    }

    long size = ftell(f);
    if (size < 0) {
        fclose(f);
        return -1;
    }

    rewind(f);

    size_t ulen = (size_t) size;
    char* buff = malloc(ulen + 1);
    if (!buff) {
        fclose(f);
        return -1;
    }

    size_t nread = fread(buff, 1, ulen, f);
    fclose(f);

    if (nread != ulen) {
        free(buff);
        return -1;
    }

    buff[nread] = '\0';

    int rc = parse_config(cfg, buff);

    free(buff);
    return rc;
}
