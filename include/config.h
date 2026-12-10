#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>

#define MAX_LOCATIONS 16
#define MAX_SERVERS 10


typedef enum {
    LOC_NONE=0, 
    LOC_STATIC, 
    LOC_PROXY
} LocType;

typedef struct {
    char prefix[200];
    LocType type;
    char root[256];
    char upstream_host[64];
    int upstream_port;
} Location;

typedef struct {
    int port;
    char name[64];
    char root[64];
    Location locations[MAX_LOCATIONS];
    int nlocations;
} ServerBlock;

typedef struct {
    int workers;
    ServerBlock servers[MAX_SERVERS];
    int nservers;
} NgnixConfig;

int parse_config(NgnixConfig *cfg, char* buf);
int config_load(NgnixConfig* cfg, const char* path);
