// For std::filesystem::copy_file(), which else copies 1 KB at a time. In Syscalls.cpp.
#pragma once
#include <sys/types.h>
#ifdef __cplusplus
extern "C"
#endif
ssize_t sendfile(int out, int in, off_t *offset, size_t count);   // offset: where in `in`, moved on by what it returns
