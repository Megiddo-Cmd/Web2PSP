#include "pspiofilemgr.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define ROOT "/tmp/web2psp_mock_mstick"
static int fail_write;
void mock_psp_io_fail_writes(int on){fail_write=on;}
static int map_path(const char*in,char*out,size_t cap){const char*rel;if(!in)return -1;if(strncmp(in,"ms0:/",5)!=0)return -1;rel=in+5;if(snprintf(out,cap,ROOT"/%s",rel)>=(int)cap)return -1;return 0;}
int sceIoMkdir(const char*p,int mode){char b[512],*q;int r=0;if(map_path(p,b,sizeof(b))<0)return -1;for(q=b+1;*q;q++)if(*q=='/'){*q=0;if(mkdir(b,(mode_t)mode)<0&&errno!=EEXIST)r=-1;*q='/';}if(mkdir(b,(mode_t)mode)<0&&errno!=EEXIST)r=-1;return r;}
SceUID sceIoOpen(const char*p,int flags,int mode){char b[512];int f=O_RDONLY;if(map_path(p,b,sizeof(b))<0)return -1;if(flags&PSP_O_WRONLY)f=O_WRONLY;if(flags&PSP_O_CREAT)f|=O_CREAT;if(flags&PSP_O_TRUNC)f|=O_TRUNC;return open(b,f,(mode_t)mode);}
SceOff sceIoLseek(SceUID fd,SceOff off,int whence){return (SceOff)lseek(fd,(off_t)off,whence);}
int sceIoRead(SceUID fd,void*d,unsigned int n){return (int)read(fd,d,n);}
int sceIoWrite(SceUID fd,const void*d,unsigned int n){if(fail_write)return -1;return (int)write(fd,d,n);}
int sceIoClose(SceUID fd){return close(fd);}
int sceIoRemove(const char*p){char b[512];if(map_path(p,b,sizeof(b))<0)return -1;return unlink(b);}
int sceIoRename(const char*a,const char*b){char x[512],y[512];if(map_path(a,x,sizeof(x))<0||map_path(b,y,sizeof(y))<0)return -1;return rename(x,y);}
