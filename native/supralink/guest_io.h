#ifndef SUPRALINK_GUEST_IO_H
#define SUPRALINK_GUEST_IO_H
#if __STDC_HOSTED__
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#else
#ifdef __cplusplus
extern "C" {
#endif
void *fopen(const char*,const char*);
unsigned fread(void*,unsigned,unsigned,void*),fwrite(const void*,unsigned,unsigned,void*);
int fclose(void*),rename(const char*,const char*);
int open(const char*,int,...),read(int,void*,unsigned),write(int,const void*,unsigned),close(int);
#ifdef __cplusplus
}
#endif
#endif
static inline void trace_event(const char *message) {
#ifdef SUPRALINK_EMULATOR
    unsigned len=0;
    while(message[len]) ++len;
    int serial=open("/dev/ser1",1);
    if(serial>=0) { write(serial,message,len); close(serial); }
#else
    (void)message;
#endif
}
#endif
