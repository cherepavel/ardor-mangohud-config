// Intel 3D load for the game hosting MangoHud. Count each DRM client only once.
#define _GNU_SOURCE
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <stdlib.h>

typedef unsigned long long U64;
typedef struct { U64 id, busy; } Client;
static Client prev[2048], now[2048];
static int n, old;
static uid_t uid;

static int scan_pid(const char *pid) {
    char path[96], link[128], data[4096];
    struct stat st;
    snprintf(path,sizeof path,"/proc/%s/fd",pid);
    if (stat(path,&st) || st.st_uid!=uid) return 0;
    DIR *d=opendir(path);
    if (!d) return 0;
    struct dirent *f;
    while ((f=readdir(d)) && n<2048) {
        if (f->d_name[0]=='.') continue;
        ssize_t z=readlinkat(dirfd(d),f->d_name,link,sizeof link-1);
        if (z<0) continue;
        link[z]=0;
        if (strcmp(link,"/dev/dri/renderD128") && strcmp(link,"/dev/dri/card0")) continue;
        snprintf(path,sizeof path,"/proc/%s/fdinfo/%.16s",pid,f->d_name);
        int fd=open(path,O_RDONLY|O_CLOEXEC);
        if (fd<0) continue;
        z=read(fd,data,sizeof data-1);
        close(fd);
        if (z<=0) continue;
        data[z]=0;
        char *id=strstr(data,"drm-client-id:"), *engine=strstr(data,"drm-engine-render:");
        if (!id || !engine || !strstr(data,"0000:00:02.0")) continue;
        Client c;
        if (sscanf(id,"drm-client-id: %llu",&c.id)!=1 ||
            sscanf(engine,"drm-engine-render: %llu ns",&c.busy)!=1) continue;
        int i=0;
        while (i<n && now[i].id!=c.id) ++i;
        if (i==n) now[n++]=c;
    }
    closedir(d);
    return 1;
}

static int missing(void) { puts("--"); return 0; }
int main(int argc, char **argv) {
    if (argc!=2 || !*argv[1] || strspn(argv[1],"0123456789")!=strlen(argv[1]) || strlen(argv[1])>10) return missing();
    uid=getuid();
    char path[128], ns[64];
    struct stat st;
    if (stat("/proc/self/ns/pid",&st)) return missing();
    snprintf(ns,sizeof ns,"%lu",(unsigned long)st.st_ino);
    snprintf(path,sizeof path,"/run/user/%u/mangohud-intel-%s-%s",uid,ns,argv[1]);
    int fd=open(path,O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd<0 || flock(fd,LOCK_EX) || fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_uid!=uid) return missing();
    FILE *cache=fdopen(fd,"r+");
    if (!cache) return missing();
    U64 last=0, busy=0;
    if (fscanf(cache,"%llu",&last)==1)
        while (old<2048 && fscanf(cache,"%llu%llu",&prev[old].id,&prev[old].busy)==2) ++old;
    if (!scan_pid(argv[1])) return missing();
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    U64 t=ts.tv_sec*1000000000ULL+ts.tv_nsec;
    int matches=0;
    rewind(cache);
    fprintf(cache,"%llu\n",t);
    for (int i=0;i<n;++i) {
        fprintf(cache,"%llu %llu\n",now[i].id,now[i].busy);
        for (int j=0;j<old;++j) if (prev[j].id==now[i].id) {
            if (now[i].busy>=prev[j].busy) busy+=now[i].busy-prev[j].busy;
            ++matches;
            break;
        }
    }
    if (fflush(cache) || ftruncate(fd,ftell(cache))) return missing();
    fclose(cache);
    if (!n) { puts("0%"); return 0; }
    if (!matches || t<=last || t-last>5000000000ULL) return missing();
    double percent=100.0*busy/(t-last);
    printf("%.0f%%\n",percent>100?100:percent);
    return 0;
}
