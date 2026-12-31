#define _POSIX_C_SOURCE 200809L
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include "dashboard.h"
#include "ignition_sweep.h"
#include "factory_tires.h"
#include "../src/diag_link.h"
#include "../src/gauge_core.h"
#include "guest_io.h"
#include "installer_gateway.h"

#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
int run_factory_tires(int parent);
int run_mhd_maps(int argc, char **argv);
int run_exhaust_flap(int argc, char **argv);
int run_bm3(int argc, char **argv);
int run_mg_flasher(int argc, char **argv);

enum { DME_TIMEOUT_MS=650, CHASSIS_TIMEOUT_MS=150, CHASSIS_RETRY_MS=10000 };
enum { COLLECT_RETRY=-1, COLLECT_STOP, COLLECT_RESTORED, COLLECT_CHASSIS_FAILED, COLLECT_YIELD, COLLECT_EMPTY, COLLECT_NO_DATA };

struct most_probe {
    pthread_t thread;
    pthread_mutex_t lock;
    int usable, active, complete;
    struct diag_link candidate;
};

/* Keep polling Ethernet while a separate link opens MOST and verifies DME RPM. */
static void *probe_most(void *context) {
    struct most_probe *probe=context;
    diag_link_try_most(&probe->candidate);
    pthread_mutex_lock(&probe->lock);
    probe->complete=1;
    pthread_mutex_unlock(&probe->lock);
    return NULL;
}

static void start_probe(struct most_probe *probe,struct diag_link *link) {
    if(!probe->usable || probe->active || !link->most_usable) return;
    diag_link_init(&probe->candidate,&link->cfg);
    /* Hold the same socket in both threads. Each closes its own reference
     * when it stops issuing reads, before potentially slow DSI teardown. */
    probe->candidate.lock=dup(link->lock);
    if(probe->candidate.lock<0) {
        link->most_retry_at=bd_mono_ms()+1000;
        return;
    }
    probe->complete=0;
    probe->active=pthread_create(&probe->thread,NULL,probe_most,probe)==0;
    if(!probe->active) {
        diag_link_drop(&probe->candidate);
        probe->usable=0;
    }
}

static int probe_complete(struct most_probe *probe) {
    if(!probe->active) return 0;
    pthread_mutex_lock(&probe->lock);
    int complete=probe->complete;
    pthread_mutex_unlock(&probe->lock);
    return complete;
}

static int finish_probe(struct most_probe *probe,struct diag_link *link) {
    if(!probe->active) return 0;
    pthread_join(probe->thread,NULL);
    probe->active=0;
    if(probe->candidate.on_most) {
        diag_link_drop(link);
        *link=probe->candidate;
        return 1;
    }
    link->most_retry_at=probe->candidate.most_retry_at;
    link->most_usable=probe->candidate.most_usable;
    return 0;
}

/* SupraLink's channel table contains read-only DIDs. Return zero for an
 * unavailable channel and -1 only when the transport must be reopened. */
static int query(struct diag_link *link, unsigned ecu, unsigned service, unsigned id,
                 unsigned char result[64], struct pump_test_result *test) {
    unsigned size = service == 1 ? 2 : 3;
    const unsigned char request[] = {service, service == 1 ? id : id >> 8, id};
    const unsigned char prefix[] = {service + 0x40, request[1], request[2]};
    unsigned char reply[3 + 255];
    unsigned negative;
    /* Optional chassis reads have their own budget and do not count as loss of the DME path. */
    int n=ecu==0x29 ? diag_hsfz_exchange(link->fd,ecu,request,size,prefix,size,
                                         reply,size+64,CHASSIS_TIMEOUT_MS,&negative) :
                       diag_link_request(link,ecu,request,size,prefix,size,
                                         reply,test?sizeof reply:size+64,DME_TIMEOUT_MS,&negative);
    if(test) {
        memset(test,0,sizeof *test);
        if(n>=(int)size) {
            test->status=PUMP_OK;
            test->length=(unsigned char)(n-size);
            unsigned copied=test->length<sizeof test->data ? test->length : sizeof test->data;
            memcpy(test->data,reply+size,copied);
        } else if(n==-2) {
            test->status=PUMP_NRC;
            test->nrc=(unsigned char)negative;
        } else if(link->request_timed_out) test->status=PUMP_TIMEOUT;
        else test->status=n==-1 ? PUMP_LINK_LOST : PUMP_NO_REPLY;
    }
    if(n < 0) return n == -1 ? -1 : 0;
    unsigned payload = (unsigned)n - size;
    if(payload>64) return 0; /* The probe already retained the raw reply above. */
    memcpy(result, reply + size, payload);
    return (int)payload;
}

static int pump_test_index(unsigned ch) {
    switch(ch) {
    case PUMP_TARGET: return PROBE_PUMP_TARGET;
    case PUMP_ACTUAL: return PROBE_PUMP_ACTUAL;
    case PUMP_AMPS: return PROBE_PUMP_AMPS;
    case TURBO_PUMP_ACTUAL: return PROBE_TURBO_FEEDBACK;
    case TURBO_PUMP_TARGET: return PROBE_TURBO_TARGET;
    case RADIATOR_FAN_REQUEST: return PROBE_FAN_REQUEST;
    default: return -1;
    }
}

static int channel_index(unsigned ch) {
    for(unsigned i=0;i<COUNT(channels);++i) if(channels[i].channel==ch) return (int)i;
    return -1;
}

static uint64_t fast_group(unsigned page) {
    if(page==0) return BIT(BOOST)|BIT(RPM)|BIT(PRESSURE);
    if(page==OIL_PAGE || page==G_METER_PAGE || page==TRACKDAY_PAGE) return BIT(RPM)|BIT(PRESSURE);
    if(page==INTAKE_PAGE) return BIT(RAIL_ACTUAL)|BIT(RAIL_TARGET);
    if(page==IGNITION_PAGE) return (BIT(CYL6)<<1)-BIT(CYL1);
    return 0;
}

/* Read the visible fast DME values in a single 0x22 exchange. A partial or
 * unexpected response must never be interpreted as a different gauge. */
enum { GROUP_TEMPORARY = -2, GROUP_UNAVAILABLE = -3 };
static int read_fast_group(struct diag_link *link,uint64_t mask,uint64_t publish,
                           struct snapshot *sample,
                           uint64_t last[],uint64_t started,int load) {
    unsigned members[6];
    unsigned char request[1+2*COUNT(members)+4]={0x22},reply[64];
    const unsigned char positive=0x62;
    unsigned count=0, size=1, expected=1, negative;
    for(unsigned i=0;i<COUNT(channels);++i) {
        const struct scalar *r=channels+i;
        if(!(mask & BIT(r->channel))) continue;
        if(count==COUNT(members) || r->target!=0x12 || r->service!=0x22) return 0;
        members[count++]=i;
        request[size++]=(unsigned char)(r->id>>8);
        request[size++]=(unsigned char)r->id;
        expected+=2+r->bytes;
    }
    /* Keep these private to the ignition filter. They must never count as
     * a scheduled oil-pressure/RPM pair or refresh another page's readings. */
    if(load) {
        request[size++]=0x48; request[size++]=0x07;
        request[size++]=0x58; request[size++]=0x13;
        expected+=7;
        sample->ignition_load=IGN_LOAD_OFF;
    }
    int n=diag_link_request(link,0x12,request,size,&positive,1,reply,sizeof reply,DME_TIMEOUT_MS,&negative);
    if(n==-1) return -1;
    if((n==-2 && negative==0x21 && (diag_link_on_most(link) ||
        mask==fast_group(IGNITION_PAGE) || (mask & BIT(IGN_OUTPUT)))) ||
       (diag_link_on_most(link) && n==-3)) return GROUP_TEMPORARY;
    if(n!=(int)expected) return 0;
    unsigned pos=1;
    int unavailable=0;
    for(unsigned j=0;j<count;++j) {
        if(memcmp(reply+pos,request+1+2*j,2)!=0) return 0;
        const struct scalar *r=channels+members[j];
        /* A MOST comparison has no use for a partial sweep. Reject it
         * before any unavailable angle can displace a good single read. */
        if(mask==fast_group(IGNITION_PAGE) && diag_link_on_most(link)) {
            double angle;
            if(!scalar_value(r,reply+pos+2,r->bytes,&angle)) unavailable=1;
        }
        pos+=2+r->bytes;
    }
    if(unavailable) return GROUP_UNAVAILABLE;
    if(load) {
        if(reply[pos]!=0x48 || reply[pos+1]!=7 || reply[pos+4]!=0x58 || reply[pos+5]!=0x13)
            return 0;
        if(bd_mono_ms()-started<=IGN_LOAD_MS &&
           ignition_loaded(256u*reply[pos+2]+reply[pos+3],reply[pos+6]))
            sample->ignition_load=(unsigned char)load;
    }
    pos=1;
    for(unsigned j=0;j<count;++j) {
        unsigned i=members[j];
        const struct scalar *r=channels+i;
        if(publish & BIT(r->channel)) {
            double value;
            sample->valid &= ~BIT(r->channel);
            if(scalar_value(r,reply+pos+2,r->bytes,&value)) put(sample,r->channel,value);
            last[i]=started;
        }
        pos+=2+r->bytes;
    }
    return 1;
}

struct wheel_record {
    unsigned corner_bit, counter;
    uint64_t changed, received;
    struct wheel_values values;
};

static void update_wheels(struct snapshot *sample,const struct wheel_record records[4],uint64_t now) {
    unsigned seen=0;
    sample->valid &= ~WHEEL_BITS;
    sample->recent_tires=0;
    for(unsigned i=0;i<4;++i) {
        const struct wheel_record *r=records+i;
        if(!r->corner_bit || now-r->received>15000) continue;
        unsigned pos=0;
        while((1u<<pos)!=r->corner_bit) ++pos;
        unsigned channel=FL_P+2*pos;
        if(seen&r->corner_bit) {
            sample->valid &= ~(BIT(channel)|BIT(channel+1));
            sample->recent_tires &= ~r->corner_bit;
        } else {
            if(r->values.has_pressure) put(sample,channel,r->values.psi);
            if(r->values.has_temperature) put(sample,channel+1,r->values.celsius);
            if(r->changed && now-r->changed<15000) sample->recent_tires |= r->corner_bit;
        }
        seen |= r->corner_bit;
    }
}
/* Retry optional load data only in its normal slot. A refusal is specific
 * to the request shape. Temporary transport failures survive reconnects
 * as a cooldown, never as a permanent loss of drive history. */
struct load_retry {
    uint64_t after;
    unsigned backoff, busy;
    int disabled;
};

static int load_ready(const struct load_retry *retry,uint64_t now) {
    return !retry->disabled && now>=retry->after;
}

static void load_result(struct load_retry *retry,int result,int timeout,uint64_t now) {
    if(result>0) {
        retry->busy=retry->backoff=0;
        retry->after=0;
    } else if(result==0) {
        retry->disabled=1;
    } else if(timeout || result==-1 || ++retry->busy>=3) {
        retry->busy=0;
        retry->backoff=retry->backoff ? 2*retry->backoff : 4000;
        if(retry->backoff>30000) retry->backoff=30000;
        retry->after=now+retry->backoff;
    }
}

/* HSFZ can fit RPM and filling in the six-angle request. Each request
 * shape has its own capability and retry state across page and link changes. */
struct hsfz_request {
    uint64_t retry_at;
    unsigned wait_ms, incomplete;
    int refused;
};

static int hsfz_ready(const struct hsfz_request *r,uint64_t now) {
    return !r->refused && now>=r->retry_at;
}

static void hsfz_result(struct hsfz_request *r,int result,uint64_t now) {
    if(result>0) {
        r->retry_at=r->wait_ms=0;
    } else if(result==0) {
        r->refused=1;
    } else {
        r->wait_ms=r->wait_ms ? 2*r->wait_ms : 4000;
        if(r->wait_ms>30000) r->wait_ms=30000;
        r->retry_at=now+r->wait_ms;
    }
}

struct page_subscription {
    struct hsfz_request loaded, angles, timing;
    unsigned page, generation;
    int full_load, pump_on_most, flow_dropped_link;
    struct load_retry summary_load, stats_load;
    int ignition_stats, summary_disabled; /* Survive a transport reconnect. */
    unsigned char pump_failure[COOLING_PROBES];
};

/* One HSFZ exchange per turn. Try the original six DIDs before giving
 * up on groups. An unsupported extension must not silence live angles. */
static int hsfz_angles(struct diag_link *link,struct page_subscription *sub,
                       struct snapshot *s,struct ignition_sweep *sweep,
                       uint64_t last[],uint64_t now) {
    const uint64_t mask=fast_group(IGNITION_PAGE);
    const int load=hsfz_ready(&sub->loaded,now);
    struct hsfz_request *request=load ? &sub->loaded : &sub->angles;
    int result=read_fast_group(link,mask,mask,s,last,now,load ? IGN_LOAD_PAIRED : 0);
    const uint64_t completed=bd_mono_ms();
    sweep->seen=0;
    if(result<=0) s->valid&=~mask;
    if(result>0 && (s->valid & mask)==mask && completed-now<=IGNITION_SWEEP_MS) {
        /* Keep HSFZ's exchange-wide skew bound and drift check. */
        for(unsigned ch=CYL1;ch<=CYL6;++ch)
            record_cylinder(sweep,s,ch,ch==CYL1?now:completed);
        request->incomplete=0;
        hsfz_result(request,result,completed);
    } else {
        sweep->candidates=0;
        s->ignition.time=0;
        s->ignition_load=IGN_LOAD_OFF;
        if(result<=0 || ++request->incomplete>=3) {
            hsfz_result(request,result>0 ? GROUP_TEMPORARY : result,completed);
            request->incomplete=0;
        }
    }
    return result;
}

static int collect(struct diag_link *link,struct enet_target target,int parent,struct page_subscription *subscription,
                   unsigned link_generation,unsigned *disabled_groups,
                   struct most_probe *probe,uint64_t *chassis_retry_at) {
    struct snapshot sample={0};
    sample.enet=target;
    sample.page=subscription->page;
    sample.page_generation=subscription->generation;
    sample.link_generation=link_generation;
    struct wheel_record records[4]={{0}};
    unsigned chassis_step=0;
    int matched=0;
    const int on_most=diag_link_on_most(link);
    int reported=0,received_data=0,no_readings=0;
    if(subscription->pump_on_most!=on_most) {
        subscription->flow_dropped_link=0;
        memset(subscription->pump_failure,0,sizeof subscription->pump_failure);
        subscription->pump_on_most=on_most;
    }
    for(unsigned i=0;i<COUNT(sample.pump_test);++i)
        sample.pump_test[i].status=subscription->pump_failure[i];
    /* Count completed foreground and watch exchanges, independent of their
     * duration. A grouped reply advances each of its channels together. */
    uint64_t turn_number=0,last_turn[CHANNELS]={0};
    unsigned confirmed_groups=0;
    unsigned slow_groups=0,costly_pages=0;
    int deferred=0;
    struct ignition_sweep ignition={0};
    unsigned next_cylinder=CYL1;
    uint64_t sweep_finished=0, sweep_started=0;
    int sweep_ok=0; /* Ordered scalar pass, independent of display expiry. */
    /* Prime both groups on entry. After that give the visible cylinders
     * three turns per summary, with at most one extra confirmation. */
    enum { FAILURE_LIMIT=3, CYLINDER_TURNS=3 };
    unsigned cylinder_failures=0, summary_failures=0, consecutive_failures=0;
    unsigned next_summary=IGN_OUTPUT;
    unsigned cylinders_left=1;
    int may_confirm=0, summary_deferred=0, load_boundary=0;
    uint64_t stats_due=0, ignition_retry_at=0, timeout_until=0;
    unsigned ignition_backoff=0;
    uint64_t single_cost[CHANNELS]={0};
    uint64_t single_values=0, rail_singles=0;
    uint64_t primed=0,carried=0;
    uint64_t previous_read=0,penultimate_read=0;
    uint64_t received_at[COUNT(channels)]={0};
    uint64_t started=bd_mono_ms(), last[COUNT(channels)]={0}, chassis_due=started;
    uint64_t last_secondary=started,last_reading=started;
    /* Drive watch (dashboard.h). watch_last records every read from either
     * source and spans page changes; last[] keeps the visible page's turns. */
    const uint64_t watch=watch_channels(on_most);
    const unsigned cylinder_page=1u<<IGNITION_PAGE;
    /* Fixed background schedule. Visible signals use most_interval(). */
    const unsigned watch_scale=on_most ? 4 : 1, busy_lend_ms=on_most ? 4000 : 2000;
    uint64_t watch_last[COUNT(channels)]={0}, watch_sweep_due=started+1000, watch_cost=0, busy_lend_at=started+(on_most ? busy_lend_ms : 0);
    unsigned watch_cylinder=0, watch_sweeps=0, sweep_ms=0;
    uint64_t stats_started=0;
    /* Learn the cost of separate angles only after three slow groups.
     * Never interrupt a healthy fast startup with calibration reads. */
    unsigned slow_angles=0, probe_ms=0;
    /* Cost belongs to a request shape, not the page. A slow short
     * fallback must not prevent a recovered extended read. */
    enum { LOADED_ANGLES=1, BARE_ANGLES=2 };
    unsigned measured_angles=0, costly_angles=0, probe_shape=0;
    int watch_follow=-1;
    if(chassis_due<*chassis_retry_at) chassis_due=*chassis_retry_at;
    while(diag_running && getppid()==parent) {
        unsigned char data[64];
        sample.ignition_load=IGN_LOAD_NONE;
        uint64_t now=bd_mono_ms();
        diag_link_tick(link);
        /* Check both descriptors in the existing nonblocking page poll.
         * Keep the waiter queued until any borrowing probe has stopped. */
        struct pollfd control[]={{0,POLLIN,0},{link->lock,POLLIN,0}};
        int ready=poll(control,on_most ? 1 : 2,0);
        if(ready>0 && !on_most && control[1].revents) return COLLECT_YIELD;
        if(!on_most && link->cfg.transport==DIAG_PREFER_MOST) {
            if(probe_complete(probe) && finish_probe(probe,link)) return COLLECT_RESTORED;
            if(now>=link->most_retry_at) start_probe(probe,link);
        }
        if(ready>0 && (control[0].revents&POLLIN)) {
            unsigned char selected;
            const int got=(int)read(0,&selected,1);
            if(got==1 && (selected==CONTROL_FULL_LOAD || selected==CONTROL_PART_LOAD || selected==CONTROL_IGNITION_STATS)) {
                int stats=selected==CONTROL_IGNITION_STATS;
                if(subscription->ignition_stats!=stats) {
                    /* A queued return can discard the hidden load reply.
                     * Keep the boundary until a packet actually goes out. */
                    if(on_most && sample.page==IGNITION_PAGE) load_boundary=1;
                    if(!on_most && sample.page==IGNITION_PAGE) {
                        /* Never resume half a scalar pass or confirm an
                         * outlier across an intervening hidden visit. */
                        load_boundary=1;
                        next_cylinder=CYL1;
                        ignition.seen=ignition.candidates=0;
                        sample.ignition.time=0;
                        watch_cylinder=watch_sweeps=0;
                        stats_started=0;
                        probe_ms=slow_angles=0;
                    }
                    subscription->ignition_stats=stats;
                    if(!stats && sample.ignition.hold>2000) sample.ignition.hold=2000;
                    cylinders_left=1;
                    may_confirm=0;
                    stats_due=0;
                }
                const int was=subscription->full_load;
                subscription->full_load=selected==CONTROL_FULL_LOAD;
                if(subscription->full_load && !was) {
                    const uint64_t soon=now+watch_sweep_interval(1,sweep_ms);
                    if(watch_sweep_due>soon) watch_sweep_due=soon;
                }
            } else if(got==1 && selected<=LAST_COLLECTOR_PAGE) {
                /* A repeated G-meter selection can represent a new visit after
                 * the user switched away and back before the previous ack. */
                const uint64_t shared=page_channels(sample.page) & page_channels(selected);
                carried=on_most ? shared & sample.valid : 0;
                sample.page_generation=++subscription->generation;
                subscription->page=sample.page=selected;
                stats_started=0;
                probe_ms=slow_angles=0;
                subscription->flow_dropped_link=0;
                sample.valid=0;
                memset(sample.pump_test,0,sizeof sample.pump_test);
                memset(subscription->pump_failure,0,sizeof subscription->pump_failure);
                sample.ignition.time=0;
                ignition.seen=0;
                next_cylinder=CYL1;
                sweep_finished=timeout_until=0;
                sweep_ok=0;
                ignition.candidates=0;
                cylinder_failures=summary_failures=consecutive_failures=0;
                next_summary=IGN_OUTPUT;
                cylinders_left=1;
                may_confirm=summary_deferred=0;
                stats_due=0;
                primed=rail_singles=0;
                deferred=0;
                ignition_retry_at=ignition_backoff=0;
                slow_groups=0;
                previous_read&=carried;
                penultimate_read&=carried;
                started=now;
                last_secondary=now;
                for(unsigned ch=0;ch<CHANNELS;++ch)
                    if(!(shared & BIT(ch))) last_turn[ch]=turn_number;
                /* Preserve shared polling history. Reacquire coolant on entry
                 * to Oil before its shorter Overview deadline expires. */
                for(unsigned i=0;i<COUNT(channels);++i) {
                    const unsigned ch=channels[i].channel;
                    if(!on_most || !(shared & BIT(ch)) || (selected==OIL_PAGE && ch==COOLANT))
                        last[i]=0;
                }
                memset(records,0,sizeof records);
                chassis_step=0;
                chassis_due=now<*chassis_retry_at?*chassis_retry_at:now;
                watch_cylinder=watch_sweeps=0;
                watch_follow=-1;
                if(selected==IGNITION_PAGE) {
                    /* Unblock the plugin's next selection before a silent
                     * first group can hold the control pipe for a timeout. */
                    struct snapshot ack={0};
                    ack.page=selected;
                    ack.time=now;
                    ack.page_generation=sample.page_generation;
                    ack.link_generation=link_generation;
                    ack.enet=target;
                    if(on_most) ack.recent_tires=SNAPSHOT_DME_MOST;
                    if(write(1,&ack,sizeof ack)!=sizeof ack) return COLLECT_STOP;
                    continue;
                }
            }
        }
        int selected=-1;
        const int hsfz_page=!on_most && sample.page==IGNITION_PAGE;
        const int hsfz_stats=hsfz_page && subscription->ignition_stats;
        const unsigned angle_shape=hsfz_ready(&subscription->loaded,now) ? LOADED_ANGLES : BARE_ANGLES;
        const int can_group=angle_shape==LOADED_ANGLES || hsfz_ready(&subscription->angles,now);
        /* Stats retains the drive watch without foreground timing traffic. */
        const uint64_t wanted=hsfz_stats ? 0 : page_channels(sample.page);
        unsigned page_bit=1u<<sample.page;
        const int most_ignition=on_most && sample.page==IGNITION_PAGE;
        const int stats=most_ignition && subscription->ignition_stats;
        /* Successful singles establish availability, never a shared sample.
         * Probe only between complete sweeps on the visible page. */
        const uint64_t cylinders=fast_group(IGNITION_PAGE);
        const int retry_group=most_ignition && deferred && !stats && sweep_finished &&
            next_cylinder==CYL1 && watch_follow<0 && now>=ignition_retry_at &&
            sweep_ok && now>=timeout_until;
        const int ignition_groups=most_ignition && (!deferred || retry_group) && !(*disabled_groups & page_bit);
        /* MOST Ignition schedules its two groups separately below. */
        const int generic_group=!deferred && !most_ignition && !((*disabled_groups | costly_pages) & page_bit);
        uint64_t group=generic_group ? fast_group(sample.page) : 0;
        /* Get the first readings on screen before an unknown group can time out. */
        int grouped=group && ((confirmed_groups & page_bit) || (primed & group)==group);
        if(hsfz_page) grouped=can_group && !probe_ms && !(costly_angles & angle_shape) &&
                              next_cylinder==CYL1;
        /* Once a due boost or shift-light RPM read has missed two turns, it
         * gets the next slot. The third slot remains available to other gauges. */
        uint64_t reserved=(sample.page==0 && !grouped && !on_most) ?
            (BIT(BOOST)|BIT(RPM)) & ~(previous_read|penultimate_read) : 0;
        /* HSFZ gives a due manifold read alternate turns. */
        if(sample.page==INTAKE_PAGE && !on_most && !(previous_read & BIT(MANIFOLD)))
            reserved|=BIT(MANIFOLD);
        enum { NORMAL_TURN, FLOW_TURN, RESERVED_TURN, BOOST_TURN, OVERDUE_TURN, RPM_TURN, CARRY_TURN };
        enum { OVERVIEW_PRIORITY_MS=40, OVERVIEW_SERVICE_MS=1500 };
        int reserved_selected=NORMAL_TURN;
        int read_wheels=!on_most && sample.page==0;
        uint64_t earliest=read_wheels ? chassis_due : UINT64_MAX, best=0;
        unsigned fastest=~0u;
        unsigned chassis=read_wheels && now>=chassis_due;
        if(chassis) best=1+now-chassis_due;
        const int waiting_stats=stats && stats_due>now;
        if(waiting_stats) earliest=stats_due;
        const unsigned candidates=ignition_groups || waiting_stats ? 0 : COUNT(channels);
        for(unsigned i=0;i<candidates;++i) {
            const struct scalar *r=channels+i;
            if(stats && r->channel>CYL6) continue;
            if(r->channel==TURBO_PUMP_CURRENT) continue; /* read with TURBO_PUMP_ACTUAL */
            if(!(wanted & BIT(r->channel)) || (on_most && r->target!=0x12)) continue;
            // A silent test channel must not force the whole page into a reconnect loop.
            if(r->channel==FUEL_FLOW && subscription->flow_dropped_link) continue;
            /* A silent pump can retire the socket. Retry it on the next visit
             * or transport so the remaining DIDs get a turn after reconnect. */
            if(sample.page==OIL_PAGE) {
                int pump=pump_test_index(r->channel);
                if(pump>=0 && subscription->pump_failure[pump]) continue;
                /* Reconsider a refused read on the next page visit or link. */
                if(pump>=0 &&
                   sample.pump_test[pump].status==PUMP_NRC && sample.pump_test[pump].nrc==0x31) continue;
            }
            /* Complete each individual sweep in cylinder order. Other ignition
             * readings earn turns between sweeps, outside the comparison window. */
            if(sample.page==IGNITION_PAGE && !grouped && r->channel!=next_cylinder &&
               (next_cylinder!=CYL1 || r->channel<=CYL6)) continue;
            unsigned interval=on_most ? most_interval(sample.page,r) : page_interval(sample.page,r,grouped);
            if(interval<fastest) fastest=interval;
            uint64_t due=last[i]?last[i]+interval:started;
            /* A carried temperature can already be due on entry. Keep it
             * eligible without charging the new page for its previous wait. */
            if(on_most && sample.page==INTAKE_PAGE && due<started &&
               (r->channel==INTAKE || r->channel==OUTSIDE)) due=started;
            if(due<earliest) earliest=due;
            if(now<due) continue;
            unsigned priority=interval<r->interval ? 75 : 0;
            /* Keep a due rail pair ahead of the faster manifold poll on a
             * busy MOST link. Overdue temperatures still age into a turn. */
            if(on_most && sample.page==INTAKE_PAGE &&
               (r->channel==RAIL_ACTUAL || r->channel==RAIL_TARGET)) priority=r->interval/2;
            /* When the DME requires separate reads, protect boost and the shift
             * lights first. Overdue slow gauges still earn turns as they age. */
            if(sample.page==0 && !grouped) {
                if(r->channel==BOOST || r->channel==RPM) priority=275;
                if(r->channel==PRESSURE) priority=on_most ? 275 : 175;
            }
            /* A serial sweep occupied the link while the summary gauges
             * waited. Count its wait for another turn from its last reply. */
            uint64_t waiting_since=due;
            if(!grouped && r->channel==CYL1 && sweep_finished>due)
                waiting_since=sweep_finished;
            uint64_t score=1+now-waiting_since+priority;
            int turn=(reserved & BIT(r->channel)) ? RESERVED_TURN : NORMAL_TURN;
            if(on_most) {
                const unsigned ch=r->channel;
                const uint64_t missed=turn_number-last_turn[ch];
                /* On a saturated link, leave room for at least one secondary
                 * exchange per round. A group needs only one slot. */
                unsigned turns=0;
                if(sample.page==INTAKE_PAGE) {
                    /* Give flow a recurring slot ahead of temperatures and
                     * background work, after the six primary live gauges. */
                    if(ch==FUEL_FLOW && missed>=12) turn=FLOW_TURN;
                    /* Five live requests with paired rails, six without.
                     * Leave two turns for flow, temperatures and watch. */
                    if(ch==BOOST || ch==RPM || ch==MANIFOLD || ch==AFR ||
                       ch==RAIL_ACTUAL || ch==RAIL_TARGET)
                        turns=grouped && !rail_singles ? 7 : 8;
                } else if(sample.page==OVERVIEW_PAGE && !grouped && (ch==PRESSURE || ch==AFR)) {
                    turns=MOST_OVERVIEW_TURNS;
                } else if(ch==RPM || ch==PRESSURE || ch==BOOST || ch==AFR) {
                    turns=ch==RPM ? MOST_RPM_TURNS : MOST_SCALAR_TURNS;
                }
                if(turns && missed>=turns) {
                    turn=RESERVED_TURN;
                    score=1+missed-turns;
                }
                /* With separate Overview reads, let oil pressure compete at
                 * 20 ms before boost and RPM claim their highest priority.
                 * Otherwise they can take two of every three slots indefinitely. */
                const int separate=sample.page==OVERVIEW_PAGE && !grouped;
                const uint64_t wait_ms=now-(last[i]?last[i]:started);
                const int urgent=!separate || !last[i] || wait_ms>=OVERVIEW_PRIORITY_MS;
                if(separate) {
                    if(ch==BOOST && urgent && missed>=MOST_RPM_TURNS &&
                       now-last_secondary<OVERVIEW_SERVICE_MS) turn=BOOST_TURN;
                    /* Keep a fixed service deadline for pressure and AFR
                     * even if the link cannot complete a full round in time. */
                    if((ch==PRESSURE || ch==AFR) && wait_ms>=OVERVIEW_SERVICE_MS) {
                        turn=OVERDUE_TURN;
                        score=wait_ms;
                    }
                }
                if(ch==RPM && urgent && sample.page!=INTAKE_PAGE && !(previous_read & BIT(RPM)) &&
                   (grouped || !(penultimate_read & BIT(RPM)))) turn=RPM_TURN;
                /* Give shared gauges nearing expiry a turn before new work
                 * on the destination page. A reply consumes this priority. */
                if(carried & BIT(ch)) {
                    if(ch==BOOST || ch==RPM || ch==PRESSURE || ch==AFR) {
                        if(now-received_at[i]>=OVERVIEW_SERVICE_MS) {
                            turn=CARRY_TURN;
                            score=now-received_at[i];
                        }
                    } else if(turn==NORMAL_TURN && sample.page==OVERVIEW_PAGE) {
                        score+=OVERVIEW_SERVICE_MS;
                    }
                }
            }
            if(turn>reserved_selected || (turn==reserved_selected && score>best)) {
                selected=(int)i; chassis=0; best=score; reserved_selected=turn;
            }
        }
        /* Spare turns read one drive-watch value that the visible page does
         * not poll: in an idle gap long enough for the read, and on a busy
         * link one turn every two seconds (four over MOST), which the visible
         * gauges' latency budgets allow. A reserved boost or RPM turn and a
         * cylinder sweep of the visible page keep priority. A started watch
         * sweep and the RPM paired with oil pressure continue first. */
        const uint64_t visible_due=earliest, hidden=watch & ~wanted;
        int background=-1, cylinder_turn=0;
        if(watch_follow>=0 && (hidden & BIT(channels[watch_follow].channel))) background=watch_follow;
        else if(watch_cylinder && (hidden & BIT(watch_cylinder))) background=channel_index(watch_cylinder);
        else {
            /* The cylinder group is tried only once another group has worked
             * on this link: a DME that ignores grouped reads would stall the
             * visible gauges for a whole timeout. Separate cylinder reads hold
             * the link for a whole sweep, which only a page without fast
             * gauges can spare. */
            const int group_sweeps=!on_most && can_group && (confirmed_groups || hsfz_stats);
            const int sweeps=(hidden & BIT(CYL1)) && (group_sweeps || fastest>=250);
            uint64_t oldest=UINT64_MAX;
            watch_follow=-1;
            watch_cylinder=watch_sweeps=0;
            for(unsigned i=0;i<COUNT(channels);++i) {
                const unsigned ch=channels[i].channel;
                if(!(hidden & BIT(ch)) || ch==RPM || (ch>=CYL1 && ch<=CYL6 && (ch!=CYL1 || !sweeps))) continue;
                const uint64_t due=ch==CYL1 ? watch_sweep_due :
                                   watch_last[i] ? watch_last[i]+watch_interval(ch)*watch_scale : started;
                if(due<earliest) earliest=due;
                if(now>=due && due<oldest) { oldest=due; background=(int)i; }
            }
            /* A grouped cylinder sweep is one exchange. It keeps its own
             * one-second clock, so a short knock correction on another page
             * is not left waiting behind the slowly changing temperatures. */
            if(sweeps && group_sweeps && now>=watch_sweep_due) {
                background=channel_index(CYL1);
                cylinder_turn=1;
            }
        }
        const int comparison_turn=ignition_groups && cylinders_left && (!stats || now>=stats_due);
        const int summary_turn=ignition_groups && !cylinders_left && !stats;
        if(summary_turn) best=1; /* Due background work may interrupt the pair. */
        const int continuing=watch_follow>=0 || watch_cylinder;
        const int visible_sweep=sample.page==IGNITION_PAGE && !hsfz_stats && !grouped && next_cylinder!=CYL1;
        const int idle=!best && visible_due>=now+(on_most ? 20 : watch_cost);
        /* Overview with separate reads already shares its third turn
         * between all other gauges on HSFZ. MOST protects due turns above. */
        const int lend=now>=busy_lend_at && (on_most || sample.page!=0 || grouped);
        const int spare=background>=0 && !reserved_selected && !visible_sweep && !comparison_turn &&
            (continuing || idle || lend || cylinder_turn);
        if(spare && !continuing && !idle && !cylinder_turn) busy_lend_at=now+busy_lend_ms;
        if(!spare && !best && !comparison_turn) {
            /* A due watch read that does not fit waits for the visible read. */
            const uint64_t until=background>=0 ? visible_due : earliest;
            const unsigned wait=until>now ? (unsigned)(until-now) : 0;
            poll(NULL,0,wait<20?(int)wait:20);
            continue;
        }
        /* If only the summary was refused, rotate its three scalar reads
         * through the same slot without losing the working cylinder group. */
        const int extended=summary_turn && load_ready(&subscription->summary_load,now);
        const int summary_single=summary_turn && !extended && (subscription->summary_disabled || summary_deferred);
        if(summary_single && !spare) {
            selected=channel_index(next_summary);
            next_summary=next_summary==IGN_TARGET ? IGN_OUTPUT : next_summary+1;
            cylinders_left=CYLINDER_TURNS;
            may_confirm=1;
        }
        uint64_t read_channels=0;
        if(comparison_turn || (summary_turn && !summary_single && !spare)) {
            const uint64_t mask=comparison_turn ? cylinders : BIT(IGN_OUTPUT)|BIT(IGN_ACTUAL)|BIT(IGN_TARGET);
            /* The six-angle MOST request stays byte-for-byte unchanged.
             * The timing slot carries RPM and relative filling. Stats has
             * no timing slot, so budget both reads as one hidden check. */
            if(stats && load_ready(&subscription->stats_load,now)) {
                int rc=read_fast_group(link,0,0,&sample,last,now,IGN_LOAD_PAIRED);
                load_result(&subscription->stats_load,rc,link->request_timed_out,bd_mono_ms());
                if(rc==-1) goto link_lost;
                // A page change during the optional check takes priority over
                // another possible timeout. Charge the attempted read either way.
                if(poll(control,1,0)>0 && (control[0].revents&POLLIN)) {
                    stats_due=now+stats_ignition_interval((unsigned)(bd_mono_ms()-now));
                    continue;
                }
            }
            const int result=read_fast_group(link,mask,mask,&sample,last,now,extended?IGN_LOAD_START:0);
            const uint64_t completed=bd_mono_ms();
            if(extended) load_result(&subscription->summary_load,result,link->request_timed_out,completed);
            const unsigned cost=(unsigned)(completed-now);
            if(stats) {
                stats_due=now+stats_ignition_interval(cost);
                if(cost>IGN_LOAD_MS || result<=0) sample.ignition_load=IGN_LOAD_OFF;
            }
            if(!stats) {
                if(comparison_turn) --cylinders_left;
                else {
                    cylinders_left=CYLINDER_TURNS;
                    may_confirm=1;
                }
            }
            read_channels=mask;
            if(result<=0) {
                /* Publish this failed attempt. ReadingHold can retain the
                 * last values as stale without refreshing their timestamps. */
                sample.valid&=~mask;
                sample.ignition_load=IGN_LOAD_OFF;
                if(link->request_timed_out) timeout_until=completed+busy_lend_ms;
                /* A refusal of the optional longer request does not imply
                 * refusal of the original three-value timing group. */
                const int permanent=!extended && (result==0 || result==-1);
                if(comparison_turn) {
                    sample.ignition.time=0;
                    ignition.seen=ignition.candidates=0;
                    if(permanent) *disabled_groups |= page_bit;
                    else if(++cylinder_failures>=FAILURE_LIMIT) deferred=1;
                } else {
                    if(permanent) subscription->summary_disabled=1;
                    else if(extended) summary_failures=0;
                    else if(++summary_failures>=FAILURE_LIMIT) summary_deferred=1;
                }
                if(++consecutive_failures>=FAILURE_LIMIT) deferred=1;
                if(deferred && !(*disabled_groups & page_bit)) {
                    /* The first healthy sweep can recover a busy route immediately.
                     * Space out failed probes, especially silent two-second waits. */
                    if(link->request_timed_out && ignition_backoff<busy_lend_ms)
                        ignition_backoff=busy_lend_ms;
                    ignition_retry_at=completed+ignition_backoff;
                    ignition_backoff=ignition_backoff ? 2*ignition_backoff : 1000;
                    if(ignition_backoff>30000) ignition_backoff=30000;
                    sweep_finished=0;
                    cylinders_left=1;
                    may_confirm=0;
                }
                if(deferred || (*disabled_groups & page_bit)) {
                    sample.ignition.time=0;
                    ignition.seen=ignition.candidates=0;
                }
                if(result==-1) goto link_lost;
            } else if(comparison_turn) {
                consecutive_failures=0;
                if(retry_group) {
                    deferred=0;
                    timeout_until=ignition_retry_at=ignition_backoff=0;
                    /* A scalar candidate cannot confirm a grouped outlier. */
                    sample.ignition.time=0;
                    ignition.candidates=0;
                }
                cylinder_failures=0;
                confirmed_groups |= page_bit;
                ignition.seen=0;
                /* One receipt timestamp. Reserve two rotations, including
                 * room for a pressure/RPM pair before a summary. */
                uint64_t period=2*cost;
                if(sample.ignition.time && completed-sample.ignition.time>period)
                    period=completed-sample.ignition.time;
                if(period>1000) period=1000;
                /* Hidden groups may be farther apart than the visible age
                 * limit. Keep the candidate through its confirmation turn. */
                if(stats) period=stats_ignition_interval(cost);
                for(unsigned ch=CYL1;ch<=CYL6;++ch)
                    record_cylinder(&ignition,&sample,ch,completed);
                /* Only unconfirmed deviations can move the summary back.
                 * A sustained confirmed deviation needs no additional read. */
                if(!stats && !cylinders_left && may_confirm &&
                   (ignition.candidates & ~sample.ignition.comparable)) {
                    cylinders_left=1;
                    may_confirm=0;
                }
                sample.ignition.hold=period*2<IGNITION_MAX_AGE_MS ? IGNITION_MAX_AGE_MS : (unsigned)(period*2);
            } else consecutive_failures=summary_failures=0;
        } else if(spare) {
            const struct scalar *r=channels+background;
            int swept=0;
            if(hsfz_stats && r->channel==CYL1 && !watch_sweeps) stats_started=now;
            read_channels=BIT(r->channel);
            if(r->channel==CYL1 && !on_most && can_group && (confirmed_groups || hsfz_stats)) {
                int result=hsfz_angles(link,subscription,&sample,&ignition,watch_last,now);
                if(result==-1) goto link_lost;
                if(result>0) confirmed_groups |= cylinder_page;
                read_channels=fast_group(IGNITION_PAGE);
                sweep_ms=(unsigned)(bd_mono_ms()-now);
                swept=1;
            } else {
                sample.valid &= ~BIT(r->channel);
                int n=query(link,r->target,r->service,r->id,data,NULL);
                if(n<0) goto link_lost;
                double v;
                if(scalar_value(r,data,n,&v)) put(&sample,r->channel,v);
                if(r->channel>=CYL1 && r->channel<=CYL6) {
                    record_cylinder(&ignition,&sample,r->channel,bd_mono_ms());
                    swept=r->channel==CYL6;
                    watch_cylinder=swept ? 0 : r->channel+1;
                    if(swept) sweep_ms=(unsigned)(bd_mono_ms()-ignition.first);
                }
            }
            if(swept) {
                /* A large deviation counts only when the next sweep repeats it. */
                if(ignition.candidates && !watch_sweeps) { watch_sweeps=1; watch_cylinder=CYL1; }
                else {
                    watch_cylinder=watch_sweeps=0;
                    if(hsfz_stats && stats_started) {
                        const unsigned cost=(unsigned)(bd_mono_ms()-stats_started);
                        watch_sweep_due=stats_started+stats_ignition_interval(cost);
                        stats_started=0;
                    } else watch_sweep_due=now+watch_sweep_interval(subscription->full_load,sweep_ms);
                }
            }
            watch_follow=r->channel==PRESSURE && (hidden & BIT(RPM)) ? channel_index(RPM) : -1;
            if(!on_most) {
                const uint64_t elapsed=bd_mono_ms()-now;
                watch_cost=watch_cost ? (3*watch_cost+elapsed+2)/4 : elapsed;
            }
        } else if(chassis) {
            int n=query(link,0x29,0x22,chassis_step?0xdc97+chassis_step:0xf150,data,NULL);
            if(n<0) {
                /* Retire the stream before a delayed chassis reply can be mistaken for a new one. */
                *chassis_retry_at=bd_mono_ms()+CHASSIS_RETRY_MS;
                return COLLECT_CHASSIS_FAILED;
            }
            if(!chassis_step) {
                matched=n==3 && data[0]==0x0f && data[1]==0x25 && data[2]==0x10;
                if(!matched) {
                    sample.valid &= ~BIT(BRAKE);
                    for(unsigned i=0;i<4;++i) records[i].corner_bit=0;
                }
            } else {
                struct wheel_record *r=records+chassis_step-1;
                int pos=wheel(data,n,&r->values);
                unsigned bit=pos<0?0:1u<<pos;
                if(!bit || bit!=r->corner_bit) r->changed=0;
                if(bit) {
                    unsigned counter=data[10]*256u+data[11];
                    unsigned delta=(counter-r->counter)&65535;
                    if(data[17] || data[18] || data[20] || data[22]==7 || data[22]==255 || delta>=32768)
                        r->changed=0;
                    else if(bit==r->corner_bit && delta) r->changed=now;
                    r->counter=counter; r->received=now;
                }
                r->corner_bit=bit;
            }
            chassis_step=matched?(chassis_step+1)%5:0;
            chassis_due=now+(matched?200:CHASSIS_RETRY_MS);
        } else {
            const struct scalar *r=channels+selected;
            read_channels=BIT(r->channel);
            const uint64_t group_reads=group & ~rail_singles;
            if(hsfz_page && grouped && (group_reads & BIT(r->channel))) {
                read_channels=group_reads;
                int result=hsfz_angles(link,subscription,&sample,&ignition,last,now);
                if(result==-1) goto link_lost;
                if(result>0) confirmed_groups |= page_bit;
                const unsigned elapsed=(unsigned)(bd_mono_ms()-now);
                if(probe_shape!=angle_shape) slow_angles=0;
                probe_shape=angle_shape;
                if(result>0 && sample.ignition.time && elapsed>=40 && !(measured_angles & angle_shape)) {
                    if(++slow_angles>=3) probe_ms=elapsed;
                } else slow_angles=0;
            } else if(hsfz_page && r->channel>=IGN_OUTPUT && r->channel<=IGN_TARGET &&
                      hsfz_ready(&subscription->timing,now)) {
                read_channels=BIT(IGN_OUTPUT)|BIT(IGN_ACTUAL)|BIT(IGN_TARGET);
                int result=read_fast_group(link,read_channels,read_channels,&sample,last,now,0);
                hsfz_result(&subscription->timing,result,bd_mono_ms());
                if(result==-1) goto link_lost;
                if(result<=0) sample.valid&=~read_channels;
            } else if(grouped && (group_reads & BIT(r->channel))) {
                int result=read_fast_group(link,group,group_reads,&sample,last,now,0);
                if(result==GROUP_TEMPORARY) {
                    /* A busy lease, timeout or busyRepeatRequest says nothing
                     * about group support. Retry after the next page selection. */
                    deferred=1;
                    continue;
                }
                if(result<=0) {
                    /* Some gateways drop the socket on unsupported requests.
                     * Remember this page even across reconnects and page changes. */
                    if(result==0 || !(confirmed_groups & page_bit)) *disabled_groups |= page_bit;
                    if(result<0) goto link_lost;
                    continue;
                }
                read_channels=group_reads;
                /* A DME can supply one rail only in the pair and the other
                 * only alone. Grant an unavailable member its own polling
                 * turns without overwriting its value on the paired turns. */
                if(sample.page==INTAKE_PAGE) rail_singles |= group_reads & ~sample.valid;
                confirmed_groups |= page_bit;
                /* MOST changes request format only for unavailable readings
                 * or protocol failures. Keep the HSFZ group cost check local. */
                uint64_t completed=bd_mono_ms(),elapsed=completed-now;
                int costly=0;
                if(!on_most && elapsed>=40) {
                    uint64_t separate=0;
                    int measured=1;
                    for(unsigned ch=0;ch<CHANNELS;++ch) {
                        if(!(group_reads & BIT(ch))) continue;
                        separate+=single_cost[ch];
                        if(!single_cost[ch]) measured=0;
                    }
                    costly=measured && 10*elapsed>=9*separate;
                }
                uint64_t group_only_values=sample.valid & group_reads & ~single_values;
                int lost_reading=on_most && sample.page!=INTAKE_PAGE &&
                                 (single_values & group & ~sample.valid);
                if(!group_only_values && (costly || lost_reading)) {
                    if(++slow_groups>=3) costly_pages |= page_bit;
                } else slow_groups=0;
            } else {
                sample.valid &= ~BIT(r->channel);
                int pump=sample.page==OIL_PAGE ? pump_test_index(r->channel) : -1;
                int n=query(link,r->target,r->service,r->id,data,pump>=0 ? &sample.pump_test[pump] : NULL);
                if(n<0) {
                    if(r->channel==FUEL_FLOW) subscription->flow_dropped_link=1;
                    if(pump>=0) subscription->pump_failure[pump]=sample.pump_test[pump].status;
                    goto link_lost;
                }
                double v;
                if(scalar_value(r,data,n,&v)) {
                    put(&sample,r->channel,v);
                    if(r->channel==SPEED) sample.speed_read=bd_mono_ms();
                }
                if(r->channel==TURBO_PUMP_ACTUAL) {
                    const int current=channel_index(TURBO_PUMP_CURRENT);
                    read_channels |= BIT(TURBO_PUMP_CURRENT);
                    sample.valid &= ~BIT(TURBO_PUMP_CURRENT);
                    if(scalar_value(channels+current,data,n,&v)) put(&sample,TURBO_PUMP_CURRENT,v);
                }
                if(read_channels & (fast_group(0)|fast_group(INTAKE_PAGE)|fast_group(IGNITION_PAGE))) {
                    /* A negative reply still took a slot. Keep value coverage
                     * separate so timing never removes a grouped-only gauge. */
                    if(!on_most) {
                        uint64_t elapsed=bd_mono_ms()-now;
                        if(!elapsed) elapsed=1; /* sub-millisecond reply */
                        uint64_t *cost=&single_cost[r->channel];
                        *cost=*cost ? (3*(*cost)+elapsed+2)/4 : elapsed;
                    }
                    single_values=(single_values & ~read_channels) | (sample.valid & read_channels);
                    /* If its individual read also failed, retry the pair. */
                    rail_singles &= ~(read_channels & ~sample.valid);
                }
                if(r->channel>=CYL1 && r->channel<=CYL6) {
                    const uint64_t completed=bd_mono_ms();
                    if(r->channel==CYL1) {
                        sweep_started=now;
                        sweep_ok=1;
                    }
                    if(!(sample.valid & read_channels)) sweep_ok=0;
                    record_cylinder(&ignition,&sample,r->channel,completed);
                    next_cylinder=r->channel==CYL6 ? CYL1 : r->channel+1;
                    if(r->channel==CYL6 && probe_ms) {
                        uint64_t separate=0;
                        for(unsigned ch=CYL1;ch<=CYL6;++ch) separate+=single_cost[ch];
                        /* Keep grouped-only values and any working comparison
                         * that a slower serial pass cannot reproduce. */
                        if((single_values & group)==group && sample.ignition.time &&
                           10*probe_ms>=9*separate) costly_angles |= probe_shape;
                        measured_angles |= probe_shape;
                        probe_ms=0;
                    }
                    if(r->channel==CYL6) {
                        sweep_finished=completed;
                        /* Charge every exchange in the hidden pass, including
                         * failed reads, against its start-to-start budget. */
                        if(stats) stats_due=sweep_started+
                            stats_ignition_interval((unsigned)(completed-sweep_started));
                    }
                }
                last[selected]=now;
                primed |= BIT(r->channel);
            }
        }
        for(unsigned i=0;i<COUNT(channels);++i)
            if(read_channels & BIT(channels[i].channel)) watch_last[i]=now;
        penultimate_read=previous_read;
        previous_read=read_channels;
        sample.time=bd_mono_ms();
        if(on_most && !(read_channels & (fast_group(OVERVIEW_PAGE)|BIT(AFR))))
            last_secondary=now;
        carried&=~read_channels;
        sample.updated=read_channels;
        for(unsigned i=0;i<COUNT(channels);++i) {
            const uint64_t bit=BIT(channels[i].channel);
            if(on_most && (read_channels & bit)) last_turn[channels[i].channel]=turn_number;
            /* Poll cadence follows request starts. Scalar freshness follows
             * receipt, including when a valid reply took most of its timeout. */
            if(read_channels & sample.valid & bit) received_at[i]=sample.time;
            unsigned ttl=channels[i].interval*3;
            if(sample.time-received_at[i]>(ttl<1800?1800:ttl)) sample.valid &= ~bit;
        }
        if(on_most) ++turn_number;
        update_wheels(&sample,records,sample.time);
        if(on_most) sample.recent_tires |= SNAPSHOT_DME_MOST;
        if(load_boundary) sample.ignition_load|=IGN_LOAD_RESET;
        if(write(1,&sample,sizeof sample)!=sizeof sample) return COLLECT_STOP;
        load_boundary=0;
        if(sample.valid & sample.updated) {
            received_data=1;
            last_reading=sample.time;
        } else if(!on_most && link->cfg.port==6801 && sample.time-last_reading>=2*DIAGNOSTIC_TTL_MS) {
            /* A peer can reject every read without closing TCP. Allow two
             * freshness windows for partial replies and scalar fallback. */
            no_readings=1;
            goto link_lost;
        }
        /* A watch value is valid only in the snapshot of its own read, so
         * every other snapshot still carries exactly the page's channels. */
        sample.valid &= ~hidden;
        if(!reported) { trace_event("SupraLink snapshot published\n"); reported=1; }
    }
    return COLLECT_STOP;

link_lost:
    if(!on_most && sample.page==IGNITION_PAGE) {
        sample.time=bd_mono_ms();
        sample.valid=sample.ignition.time=0;
        sample.updated=page_channels(sample.page);
        sample.ignition_load=IGN_LOAD_OFF;
        if(write(1,&sample,sizeof sample)!=sizeof sample) return COLLECT_STOP;
    }
    if(on_most && sample.page==IGNITION_PAGE) {
        sample.time=bd_mono_ms();
        sample.updated=page_channels(sample.page);
        sample.ignition_load=IGN_LOAD_OFF;
        sample.valid=sample.ignition.time=0;
        sample.recent_tires=SNAPSHOT_DME_MOST;
        if(write(1,&sample,sizeof sample)!=sizeof sample) return COLLECT_STOP;
    }
    if(sample.page==OIL_PAGE) {
        /* Only the cause of a terminal probe failure spans sockets. Successful
         * bytes and other live results must come from the current link. */
        memset(sample.pump_test,0,sizeof sample.pump_test);
        for(unsigned i=0;i<COUNT(sample.pump_test);++i)
            sample.pump_test[i].status=subscription->pump_failure[i];
        sample.valid=sample.updated=0;
        sample.time=bd_mono_ms();
        sample.recent_tires=on_most ? SNAPSHOT_DME_MOST : 0;
        if(write(1,&sample,sizeof sample)!=sizeof sample) return COLLECT_STOP;
    }
    if(no_readings) return COLLECT_NO_DATA;
    return received_data ? COLLECT_RETRY : COLLECT_EMPTY;
}
/* The plugin and one-shot agree on the selected suite before taking a
 * diagnostic lease. A stale action cannot target Stock or another suite.
 * Only a host fixture can inject a loopback gateway and skip the file. */
struct tuning_worker { const char *mode; unsigned suite; int (*run)(int,char**); };
static const struct tuning_worker tuning_workers[]={
    {"--mhd-maps",1,run_mhd_maps},{"--exhaust-flap",1,run_exhaust_flap},
    {"--bm3",2,run_bm3},{"--mg",3,run_mg_flasher}};
static int run_tuning(const struct tuning_worker *worker,int argc,char **argv) {
#ifdef MOST_HOST
    if(argc>=4 && !strcmp(argv[2],"--host") && !strcmp(argv[3],"127.0.0.1"))
        return worker->run(argc-1,argv+1);
    const char *preference="tuning-suite";
#else
    const char *preference=SUPRALINK_APP_DIR "tuning-suite";
#endif
    if(argc!=(worker->suite==3 ? 6 : 4) || !strcmp(argv[2],"--host")) return 2;
#ifndef MOST_HOST
    if(worker->suite==3 && strcmp(argv[3],SUPRALINK_APP_DIR "mg-flasher-profile")) return 2;
#endif
    unsigned suite=0;
    char extra;
    FILE *file=fopen(preference,"rb");
    int selected=file && fread(&suite,1,sizeof suite,file)==sizeof suite &&
                 !fread(&extra,1,1,file) && !ferror(file) && suite==worker->suite;
    if(file) fclose(file);
    if(!selected) {
        puts("Platform inactive. No command sent.");
        return 0;
    }
#if !defined(SUPRALINK_INSTALLER_GATEWAY) && !defined(VEHICLE_GATEWAY_BYTES)
    const unsigned port=46801;
#else
    const unsigned port=6801;
#endif
    char host[16], port_text[8], host_option[]="--host", port_option[]="--port", *args[16];
    const struct enet_target target=gateway_target();
    snprintf(host,sizeof host,"%u.%u.%u.%u",target.ip[0],target.ip[1],target.ip[2],target.ip[3]);
    snprintf(port_text,sizeof port_text,"%u",port);
    int n=0;
    args[n++]=argv[1]; args[n++]=host_option; args[n++]=host;
    for(int i=2;i<argc;++i) args[n++]=argv[i];
    args[n++]=port_option; args[n++]=port_text; args[n]=NULL;
    return worker->run(n,args);
}
static int enet_failure(struct enet_target target,unsigned reason) {
    struct snapshot status={0};
    status.time=bd_mono_ms();
    status.enet=target;
    status.recent_tires=SNAPSHOT_ENET_FAILED | reason;
    return write(1,&status,sizeof status)==sizeof status;
}

static struct enet_target search_gateway(void) {
    struct enet_target result={{0},ENET_UNKNOWN};
#ifdef SUPRALINK_INSTALLER_GATEWAY
    const struct enet_target settings=gateway_target();
    int found=diag_discover_gateway(result.ip,settings.ip);
    result.source=found>0 ? ENET_DISCOVERED : found<0 ? ENET_MULTIPLE : ENET_UNKNOWN;
#endif
    return result;
}

int main(int argc,char **argv) {
    if(argc==2 && !strcmp(argv[1],"--build-info")) {
        fputs("SupraLink G-meter polling collector v3\n" SUPRALINK_SNAPSHOT_ABI "\n",stderr);
        return 0;
    }
#ifdef SUPRALINK_EMULATOR
    setenv("SOCK","/idrive",1);
#endif
    int parent=getppid();
    if(argc==2 && !strcmp(argv[1],"--factory-tires")) return run_factory_tires(parent);
    if(argc==2 && !strcmp(argv[1],"--search-gateway")) {
        diag_link_signals();
        struct enet_target result=search_gateway();
        return write(1,&result,sizeof result)==sizeof result ? 0 : 1;
    }
    trace_event("SupraLink collector started\n");
    struct diag_link_cfg cfg={NULL,6801,DIAG_PREFER_MOST,DIAG_LOOP,"supralink",0};
    /* One tuning request, then exit. The telemetry loop below stays read-only. */
    for(unsigned i=0;argc>=2 && i<COUNT(tuning_workers);++i)
        if(!strcmp(argv[1],tuning_workers[i].mode)) return run_tuning(&tuning_workers[i],argc,argv);
    if(argc>1 && strcmp(argv[1],"--transport")) return 2;
    if(argc>=2 && !strcmp(argv[1],"--transport")) {
        if(argc!=3 && argc!=4) return 2;
        if(!strcmp(argv[2],"most")) cfg.transport=DIAG_MOST;
        else if(!strcmp(argv[2],"hsfz")) cfg.transport=DIAG_HSFZ;
        else if(strcmp(argv[2],"auto")) return 2;
    }
    /* Installer builds alone opt into discovery. Keep a successful address
     * across lease handoffs, never write it to either settings file. */
    struct enet_target candidate={{0},ENET_UNKNOWN};
    enum { DISCOVERY_COOLDOWN_MS=10000 };
    uint64_t next_discovery=0;
    struct enet_target settings=gateway_target();
    int ambiguous=0,empty_session=0;
    if(argc==4) {
#ifdef SUPRALINK_INSTALLER_GATEWAY
        if(cfg.transport==DIAG_MOST || !parse_installer_gateway(argv[3],strlen(argv[3]),candidate.ip) ||
           !diag_gateway_source(candidate.ip,settings.ip)) return 2;
        candidate.source=ENET_DISCOVERED;
        next_discovery=bd_mono_ms()+DISCOVERY_COOLDOWN_MS;
#else
        return 2;
#endif
    }
    char host[16];
    struct enet_target target={{0},ENET_UNKNOWN};
#if !defined(SUPRALINK_INSTALLER_GATEWAY) && !defined(VEHICLE_GATEWAY_BYTES)
    cfg.port=46801;
#endif
    struct page_subscription subscription={0};
    /* A MOST tunnel may reject a request the ENET gateway accepts. */
    unsigned link_generation=0,disabled_groups[2]={0};
    struct most_probe probe={0};
    probe.usable=pthread_mutex_init(&probe.lock,NULL)==0;
    uint64_t chassis_retry_at=0;
    struct diag_link link;
    int status=0;
    diag_link_signals();
    diag_link_init(&link,&cfg);
    while(diag_running && getppid()==parent) {
        if(probe_complete(&probe)) finish_probe(&probe,&link);
        if(link.fd<0 && !link.on_most) {
            target=gateway_target();
            if(memcmp(settings.ip,target.ip,4)) {
                settings=target;
                candidate.source=ENET_UNKNOWN;
                ambiguous=empty_session=0;
                next_discovery=0;
            }
#ifdef SUPRALINK_INSTALLER_GATEWAY
            /* Recheck the route after a handoff. Never send a temporary
             * target through the default route if the ENET link is gone. */
            link.enet_source=0;
            if(candidate.source==ENET_DISCOVERED) {
                link.enet_source=diag_gateway_source(candidate.ip,settings.ip);
                if(!link.enet_source) candidate.source=ENET_UNKNOWN;
            }
#endif
            if(candidate.source==ENET_DISCOVERED) target=candidate;
            const unsigned char *ip=target.ip;
            snprintf(host,sizeof host,"%u.%u.%u.%u",ip[0],ip[1],ip[2],ip[3]);
            if(link.cfg.transport!=DIAG_MOST) link.cfg.host=host;
        }
        int failed=0,no_data=0;
        unsigned prior_failures=link.hsfz_fails;
        if(diag_link_up(&link)) {
            ambiguous=0;
            if(link.on_most && link.cfg.transport==DIAG_PREFER_MOST) fputs("transport: MOST\n",stderr);
            trace_event("SupraLink telemetry connected\n");
            int result=collect(&link,target,parent,&subscription,++link_generation,&disabled_groups[diag_link_on_most(&link)!=0],
                               &probe,&chassis_retry_at);
            /* Only consecutive empty connections count. A handoff, page
             * probe failure or MOST session breaks the streak too. */
            const int was_empty=empty_session;
            empty_session=!link.on_most && result==COLLECT_EMPTY;
            /* A disconnect can race a lease request. Retire ENET before
             * joining a probe even when the read failed before the poll. */
            if(!link.on_most) diag_link_drop(&link);
            if(result==COLLECT_YIELD) {
                /* Reconnect ENET even if the interrupted probe is still
                 * unregistering. Only finish_probe may publish its result. */
                if(probe.active) link.most_retry_at=UINT64_MAX;
                /* Allow a full retry slot for a waiting one-shot, even if its
                 * current bind raced the close. No delay on ordinary reads. */
                if(diag_running) poll(NULL,0,2*DIAG_LEASE_POLL_MS);
                continue;
            }
            int switched=finish_probe(&probe,&link);
            if(result==COLLECT_STOP) break;
            if(switched || result==COLLECT_RESTORED) continue;
            if(link.cfg.transport==DIAG_MOST && diag_link_lost(&link)) { status=1; break; }
            if(link.on_most) diag_link_drop(&link);
            else if(result==COLLECT_CHASSIS_FAILED) continue;
            else if(cfg.port==6801) {
                /* An unsupported group can close a working socket. Keep the
                 * address through scalar fallback, but retire a silent peer
                 * after two consecutive sessions without fresh values. */
                no_data=result==COLLECT_NO_DATA;
                failed=(empty_session && was_empty) || no_data;
                if(no_data && !enet_failure(target,SNAPSHOT_ENET_NO_DATA)) break;
            }
        } else if(diag_running && link.hsfz_fails!=prior_failures) {
            empty_session=0;
            failed=1;
        }
        if(failed && diag_running) {
            /* A file is a hint, including a previously working address.
             * Search outside the lease and reconnect under the normal lease.
             * Contention and healthy MOST never trigger a search. */
            candidate.source=ENET_UNKNOWN;
            if(cfg.port==6801 && bd_mono_ms()>=next_discovery) {
                struct enet_target found=search_gateway();
                next_discovery=bd_mono_ms()+DISCOVERY_COOLDOWN_MS;
                ambiguous=found.source==ENET_MULTIPLE;
                if(found.source==ENET_DISCOVERED && memcmp(target.ip,found.ip,4)) {
                    empty_session=0;
                    candidate=found;
                    continue;
                }
            }
            if((!no_data || ambiguous) &&
               !enet_failure(target,ambiguous ? SNAPSHOT_ENET_AMBIGUOUS : 0)) break;
        }
        if(diag_running) poll(NULL,0,link.gateway_busy ? DIAG_LEASE_POLL_MS : 500);
    }
    finish_probe(&probe,&link);
    diag_link_close(&link);
    return status;
}
