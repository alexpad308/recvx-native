#ifndef RECVX_DIRECTORY_H
#define RECVX_DIRECTORY_H
#include "host/disc/disc.h"
int recvx_directory_open(RecvxDisc *disc, const wchar_t *path);
void recvx_directory_close(RecvxDisc *disc);
int recvx_directory_find(RecvxDisc *disc, const char *path, RecvxRange *result);
int recvx_directory_read(RecvxDisc *disc, uint64_t offset, void *data, size_t size);
#endif
