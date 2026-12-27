// <dirent.h> for Mac OS 9, where newlib has none. Implemented in ../Syscalls.cpp.
#pragma once

#include <sys/types.h>

#define DT_UNKNOWN 0
#define DT_FIFO 1   // never seen here, but the C++ library asks
#define DT_CHR 2
#define DT_DIR 4
#define DT_BLK 6
#define DT_REG 8
#define DT_LNK 10
#define DT_SOCK 12

struct dirent {
    ino_t d_ino;
    unsigned char d_type;
    char d_name[1024];   // UTF-8, composed (NFC); 255 UTF-16 units at most
};
typedef struct LoomDir DIR;

#ifdef __cplusplus
extern "C" {
#endif
DIR *opendir(const char *path);
struct dirent *readdir(DIR *dir);
int closedir(DIR *dir);
#ifdef __cplusplus
}
#endif
