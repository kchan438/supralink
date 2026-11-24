#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <poll.h>
#include <string.h>
#include <unistd.h>
#include "../src/most/dsi_client.h"
#include "../src/most/dsi_abi.h"
#include "../src/diag_link.h"
#include "../src/gauge_core.h"
#include "factory_tires.h"

/* The stock DSI adapter has one client per process. This worker can run
 * alongside the DME tunnel without taking its diagnostic lease. */
enum { VEHICLE_FB=5, VEHICLE_INST=0 };
struct vehicle_reader {
    pthread_mutex_t lock;
    int client, up, exited;
    unsigned epoch;
    struct factory_tires tires;
};
static void vehicle_down(void *user) {
    struct vehicle_reader *r=user;
    pthread_mutex_lock(&r->lock);
    memset(&r->tires,0,sizeof r->tires);
    r->up=0;
    ++r->epoch;
    pthread_mutex_unlock(&r->lock);
}
static void vehicle_client(void *user,uint32_t id,uint16_t dev) {
    struct vehicle_reader *r=user;
    (void)id; (void)dev;
    vehicle_down(user);
    pthread_mutex_lock(&r->lock);
    r->client=1;
    pthread_mutex_unlock(&r->lock);
}
static void vehicle_disconnected(void *user) {
    struct vehicle_reader *r=user;
    vehicle_down(user);
    pthread_mutex_lock(&r->lock);
    r->client=0;
    pthread_mutex_unlock(&r->lock);
}
static void vehicle_up(void *user,uint16_t dev) {
    struct vehicle_reader *r=user;
    (void)dev;
    vehicle_down(user);
    pthread_mutex_lock(&r->lock);
    r->up=1;
    pthread_mutex_unlock(&r->lock);
}
static void vehicle_status(void *user,uint16_t id,uint8_t op,const uint8_t *p,size_t n) {
    struct vehicle_reader *r=user;
    pthread_mutex_lock(&r->lock);
    if(r->up) factory_report(&r->tires,id,op,p,(unsigned)n,bd_mono_ms());
    pthread_mutex_unlock(&r->lock);
}
static void *vehicle_loop(void *user) {
    struct vehicle_reader *r=user;
    const dsi_handlers_t handlers={NULL,vehicle_disconnected,vehicle_client,NULL,
                                  vehicle_up,vehicle_down,vehicle_status};
    dsi_client_run("MOSTSubSystem",&handlers,r);
    vehicle_disconnected(r);
    pthread_mutex_lock(&r->lock);
    r->exited=1;
    pthread_mutex_unlock(&r->lock);
    return NULL;
}
int run_factory_tires(int parent) {
    static const uint16_t properties[]={TPM_UNITS,TPM_STATUS,TPM_PRESSURE,TPM_TEMPERATURE};
    struct vehicle_reader r;
    pthread_t thread;
    unsigned epoch=0;
    uint64_t next=0;
    memset(&r,0,sizeof r);
    diag_link_signals();
    if(most_dsi_bind()!=0 || pthread_mutex_init(&r.lock,NULL)!=0) return 1;
    dsi_client_set_target((VEHICLE_FB<<8)|VEHICLE_INST,VEHICLE_FB,VEHICLE_INST);
    dsi_client_require_target_source();
    dsi_client_set_name("supralink-tires");
    if(pthread_create(&thread,NULL,vehicle_loop,&r)!=0) return 1;
    while(diag_running && getppid()==parent) {
        uint64_t now=bd_mono_ms();
        struct factory_tires value;
        int client,up,exited;
        alarm(6); /* DSI sends, pipe output, and teardown are bounded in this process. */
        pthread_mutex_lock(&r.lock);
        client=r.client; up=r.up; exited=r.exited; value=r.tires;
        if(epoch!=r.epoch) { next=0; epoch=r.epoch; }
        pthread_mutex_unlock(&r.lock);
        if(exited || write(1,&value,sizeof value)!=(int)sizeof value) break;
        if(client && now>=next) {
            if(up) {
                for(unsigned i=0;i<sizeof properties/sizeof properties[0];++i)
                    dsi_send_fn(VEHICLE_FB,VEHICLE_INST,properties[i],1,NULL,0); /* Get */
            } else dsi_register_target();
            next=now+(up?1000:5000);
        }
        poll(NULL,0,200);
    }
    alarm(4);
    dsi_unregister_target();
    dsi_unregister_client();
    dsi_client_stop();
    pthread_join(thread,NULL);
    return 0;
}
