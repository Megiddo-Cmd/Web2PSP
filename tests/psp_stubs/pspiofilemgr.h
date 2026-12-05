#ifndef TEST_PSPIOFILEMGR_H
#define TEST_PSPIOFILEMGR_H
#include <stdint.h>
typedef int SceUID;
typedef int64_t SceOff;
#define PSP_O_RDONLY 0x0001
#define PSP_O_WRONLY 0x0002
#define PSP_O_CREAT 0x0200
#define PSP_O_TRUNC 0x0400
#define PSP_SEEK_SET 0
#define PSP_SEEK_END 2
int sceIoMkdir(const char *path,int mode);
SceUID sceIoOpen(const char *path,int flags,int mode);
SceOff sceIoLseek(SceUID fd,SceOff offset,int whence);
int sceIoRead(SceUID fd,void *data,unsigned int size);
int sceIoWrite(SceUID fd,const void *data,unsigned int size);
int sceIoClose(SceUID fd);
int sceIoRemove(const char *path);
int sceIoRename(const char *oldpath,const char *newpath);
#endif
