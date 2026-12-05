#include "storage.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
static const char *path_a="/tmp/web2psp_mock_mstick/PSP/SAVEDATA/WEB2PSP/unit_a/localstorage.json";
static const char *path_b="/tmp/web2psp_mock_mstick/PSP/SAVEDATA/WEB2PSP/unit_b/localstorage.json";
void mock_psp_io_fail_writes(int on);
static void copyfile(const char*a,const char*b){FILE*x=fopen(a,"rb"),*y=fopen(b,"wb");int c;assert(x&&y);while((c=fgetc(x))!=EOF)fputc(c,y);fclose(x);fclose(y);}
static void putfile(const char*p,const char*s){FILE*f=fopen(p,"wb");assert(f);assert(fwrite(s,1,strlen(s),f)==strlen(s));fclose(f);}
int main(int argc,char **argv){char got[64];FILE*f;size_t n;char bytes[256];char cmd[512];
 if(argc>1){assert(storage_set_project_id("unit_b")==STORAGE_OK);assert(storage_init()==STORAGE_OK);assert(local_storage_length()==0);assert(local_storage_set_item("other","isolated")==STORAGE_OK);return 0;}
 system("rm -rf /tmp/web2psp_mock_mstick");assert(mkdir("/tmp/web2psp_mock_mstick",0777)==0);assert(mkdir("/tmp/web2psp_mock_mstick/PSP",0777)==0);
 assert(storage_set_project_id("unit_a")==STORAGE_OK);assert(storage_init()==STORAGE_OK);assert(local_storage_length()==0);
 assert(local_storage_set_item("","first") == STORAGE_OK);assert(local_storage_length()==1);assert(local_storage_set_item("score","1234")==STORAGE_OK);assert(local_storage_set_item("score","5678")==STORAGE_OK);assert(local_storage_set_item("문자\"키","한글\n줄")==STORAGE_OK);assert(local_storage_set_item("empty","")==STORAGE_OK);
 assert(local_storage_get_item("score",got,sizeof(got))==STORAGE_OK&&!strcmp(got,"5678"));assert(local_storage_get_item("문자\"키",got,sizeof(got))==STORAGE_OK&&!strcmp(got,"한글\n줄"));assert(local_storage_get_item("empty",got,sizeof(got))==STORAGE_OK&&!strcmp(got,""));mock_psp_io_fail_writes(1);assert(local_storage_set_item("quota","x")==STORAGE_ERR_IO);mock_psp_io_fail_writes(0);assert(local_storage_get_item("quota",got,sizeof(got))==STORAGE_NOT_FOUND);assert(local_storage_get_item("missing",got,sizeof(got))==STORAGE_NOT_FOUND);assert(local_storage_key(0)!=NULL);assert(local_storage_key(99)==NULL);
 f=fopen(path_a,"rb");assert(f);n=fread(bytes,1,sizeof(bytes)-1,f);fclose(f);bytes[n]=0;assert(strstr(bytes,"\"version\":1")&&strstr(bytes,"\"k\":\"score\""));
 assert(storage_init()==STORAGE_OK);assert(local_storage_get_item("score",got,sizeof(got))==STORAGE_OK&&!strcmp(got,"5678"));
 assert(local_storage_remove_item("missing")==STORAGE_OK);assert(local_storage_remove_item("score")==STORAGE_OK);assert(local_storage_get_item("score",got,sizeof(got))==STORAGE_NOT_FOUND);
 copyfile(path_a,"/tmp/web2psp_mock_mstick/PSP/SAVEDATA/WEB2PSP/unit_a/localstorage.tmp");remove(path_a);assert(storage_init()==STORAGE_OK);assert(local_storage_get_item("",got,sizeof(got))==STORAGE_OK&&!strcmp(got,"first"));
 copyfile(path_a,"/tmp/web2psp_mock_mstick/PSP/SAVEDATA/WEB2PSP/unit_a/localstorage.bak");putfile(path_a,"corrupt");assert(storage_init()==STORAGE_OK);assert(local_storage_get_item("",got,sizeof(got))==STORAGE_OK&&!strcmp(got,"first"));
 snprintf(cmd,sizeof(cmd),"%s --isolated",argv[0]);assert(system(cmd)==0);f=fopen(path_b,"rb");assert(f);fclose(f); /* Separate process/project wrote only its own file. */
 putfile(path_a,"not-json");assert(storage_init()==STORAGE_ERR_FORMAT);assert(storage_flush()==STORAGE_ERR_FORMAT);assert(storage_clear()==STORAGE_OK);assert(storage_init()==STORAGE_OK);assert(local_storage_length()==0);
 assert(storage_set_project_id("bad/id")==STORAGE_ERR_ARGUMENT);
 puts("storage JSON/localStorage facade tests passed");return 0;}
