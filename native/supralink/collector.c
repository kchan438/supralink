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
#ifdef SUPRALINK_INSTALLER_GATEWAY
#include "installer_gateway.h"
#include "app_identity.h"
static const char *installer_host(char host[16]);
#endif

#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
int run_factory_tires(int parent);

enum { DME_TIMEOUT_MS=650, CHASSIS_TIMEOUT_MS=150, CHASSIS_RETRY_MS=10000 };
enum { COLLECT_RETRY=-1, COLLECT_STOP, COLLECT_RESTORED, COLLECT_CHASSIS_FAILED };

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
    probe->complete=0;
    probe->active=pthread_create(&probe->thread,NULL,probe_most,probe)==0;
    if(!probe->active) probe->usable=0;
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
    if(page==OIL_PAGE || page==G_METER_PAGE) return BIT(RPM)|BIT(PRESSURE);
    if(page==IGNITION_PAGE) return (BIT(CYL6)<<1)-BIT(CYL1);
    return 0;
}

/* Read the visible fast DME values in a single 0x22 exchange. A partial or
 * unexpected response must never be interpreted as a different gauge. */
static int read_fast_group(struct diag_link *link,uint64_t mask,struct snapshot *sample,
                           uint64_t last[],uint64_t started) {
    unsigned members[6];
    unsigned char request[1+2*COUNT(members)]={0x22},reply[64];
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
    int n=diag_link_request(link,0x12,request,size,&positive,1,reply,sizeof reply,DME_TIMEOUT_MS,&negative);
    if(n==-1) return -1;
    if(n!=(int)expected) return 0;
    unsigned pos=1;
    for(unsigned j=0;j<count;++j) {
        if(memcmp(reply+pos,request+1+2*j,2)!=0) return 0;
        pos+=2+channels[members[j]].bytes;
    }
    pos=1;
    for(unsigned j=0;j<count;++j) {
        unsigned i=members[j];
        const struct scalar *r=channels+i;
        double value;
        sample->valid &= ~BIT(r->channel);
        if(scalar_value(r,reply+pos+2,r->bytes,&value)) put(sample,r->channel,value);
        last[i]=started;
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
struct page_subscription {
    unsigned page, generation;
    int full_load, pump_on_most;
    unsigned char pump_failure[COOLING_PROBES];
};

static int collect(struct diag_link *link,int parent,struct page_subscription *subscription,
                   unsigned link_generation,unsigned *disabled_groups,
                   struct most_probe *probe,uint64_t *chassis_retry_at) {
    struct snapshot sample={0};
    sample.page=subscription->page;
    sample.page_generation=subscription->generation;
    sample.link_generation=link_generation;
    struct wheel_record records[4]={{0}};
    unsigned chassis_step=0;
    int matched=0;
    const int on_most=diag_link_on_most(link);
    int reported=0;
    if(subscription->pump_on_most!=on_most) {
        memset(subscription->pump_failure,0,sizeof subscription->pump_failure);
        subscription->pump_on_most=on_most;
    }
    for(unsigned i=0;i<COUNT(sample.pump_test);++i)
        sample.pump_test[i].status=subscription->pump_failure[i];
    unsigned most_read_ms=0;
    unsigned confirmed_groups=0;
    unsigned slow_groups=0,costly_pages=0;
    struct ignition_sweep ignition={0};
    unsigned next_cylinder=CYL1;
    uint64_t sweep_finished=0;
    uint64_t single_cost[CHANNELS]={0};
    uint64_t single_values=0;
    uint64_t primed=0;
    uint64_t previous_read=0,penultimate_read=0;
    uint64_t received_at[COUNT(channels)]={0};
    uint64_t started=bd_mono_ms(), last[COUNT(channels)]={0}, chassis_due=started;
    /* Drive watch (dashboard.h). watch_last records every read from either
     * source and spans page changes; last[] keeps the visible page's turns. */
    const uint64_t watch=watch_channels(on_most);
    const unsigned cylinder_page=1u<<IGNITION_PAGE;
    /* MOST reads take about 300 ms, so the watch reads there are rarer. */
    const unsigned watch_scale=on_most ? 4 : 1, busy_lend_ms=on_most ? 4000 : 2000;
    uint64_t watch_last[COUNT(channels)]={0}, watch_sweep_due=started+1000, watch_cost=0, busy_lend_at=started;
    unsigned watch_cylinder=0, watch_sweeps=0, sweep_ms=0;
    int watch_follow=-1;
    if(chassis_due<*chassis_retry_at) chassis_due=*chassis_retry_at;
    while(diag_running && getppid()==parent) {
        unsigned char data[64];
        uint64_t now=bd_mono_ms();
        diag_link_tick(link);
        if(!on_most && link->cfg.transport==DIAG_PREFER_MOST) {
            if(probe_complete(probe) && finish_probe(probe,link)) return COLLECT_RESTORED;
            if(now>=link->most_retry_at) start_probe(probe,link);
        }
        struct pollfd control={0,POLLIN,0};
        if(poll(&control,1,0)>0 && (control.revents&POLLIN)) {
            unsigned char selected;
            const int got=(int)read(0,&selected,1);
            if(got==1 && (selected==CONTROL_FULL_LOAD || selected==CONTROL_PART_LOAD)) {
                /* The load state spans pages and reconnects; it only changes
                 * how often a hidden cylinder sweep is due. */
                const int was=subscription->full_load;
                subscription->full_load=selected==CONTROL_FULL_LOAD;
                if(subscription->full_load && !was) {
                    const uint64_t soon=now+watch_sweep_interval(1,sweep_ms);
                    if(watch_sweep_due>soon) watch_sweep_due=soon;
                }
            } else if(got==1 && selected<=G_METER_PAGE) {
                /* A repeated G-meter selection can represent a new visit after
                 * the user switched away and back before the previous ack. */
                const uint64_t shared=page_channels(sample.page) & page_channels(selected);
                sample.page_generation=++subscription->generation;
                subscription->page=sample.page=selected;
                sample.valid=0;
                memset(sample.pump_test,0,sizeof sample.pump_test);
                memset(subscription->pump_failure,0,sizeof subscription->pump_failure);
                sample.ignition.time=0;
                ignition.seen=0;
                next_cylinder=CYL1;
                sweep_finished=0;
                primed=0;
                slow_groups=0;
                previous_read=penultimate_read=0;
                started=now;
                /* Keep the age of common MOST readings across the page handoff. */
                for(unsigned i=0;i<COUNT(channels);++i)
                    if(!on_most || !(shared & BIT(channels[i].channel))) last[i]=0;
                memset(records,0,sizeof records);
                chassis_step=0;
                chassis_due=now<*chassis_retry_at?*chassis_retry_at:now;
                watch_cylinder=watch_sweeps=0;
                watch_follow=-1;
            }
        }
        int selected=-1;
        const uint64_t wanted=page_channels(sample.page);
        unsigned page_bit=1u<<sample.page;
        uint64_t group=on_most || ((*disabled_groups | costly_pages) & page_bit) ? 0 : fast_group(sample.page);
        /* Get the first readings on screen before an unknown group can time out. */
        int grouped=group && ((confirmed_groups & page_bit) || (primed & group)==group);
        /* Once a due boost or shift-light RPM read has missed two turns, it
         * gets the next slot. The third slot remains available to other gauges. */
        uint64_t reserved=(sample.page==0 && !grouped && !on_most) ?
            (BIT(BOOST)|BIT(RPM)) & ~(previous_read|penultimate_read) : 0;
        int reserved_selected=0;
        int read_wheels=!on_most && sample.page==0;
        uint64_t earliest=read_wheels ? chassis_due : UINT64_MAX, best=0;
        unsigned fastest=~0u;
        unsigned chassis=read_wheels && now>=chassis_due;
        if(chassis) best=1+now-chassis_due;
        for(unsigned i=0;i<COUNT(channels);++i) {
            const struct scalar *r=channels+i;
            if(r->channel==TURBO_PUMP_CURRENT) continue; /* read with TURBO_PUMP_ACTUAL */
            if(!(wanted & BIT(r->channel)) || (on_most && r->target!=0x12)) continue;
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
            unsigned interval=page_interval(sample.page,r,grouped)*
                              cooling_interval_scale(sample.page,r->channel,on_most);
            if(interval<fastest) fastest=interval;
            uint64_t due=last[i]?last[i]+interval:started;
            if(due<earliest) earliest=due;
            if(now<due) continue;
            unsigned priority=interval<r->interval ? 75 : 0;
            /* When the DME requires separate reads, protect boost and the shift
             * lights first. Overdue slow gauges still earn turns as they age. */
            if(sample.page==0 && !grouped) {
                if(r->channel==BOOST || r->channel==RPM) priority=275;
                if(r->channel==PRESSURE) priority=175;
            }
            /* A serial sweep occupied the link while the summary gauges
             * waited. Count its wait for another turn from its last reply. */
            uint64_t waiting_since=due;
            if(!grouped && r->channel==CYL1 && sweep_finished>due)
                waiting_since=sweep_finished;
            uint64_t score=1+now-waiting_since+priority;
            int needs_turn=(reserved & BIT(r->channel))!=0;
            if(on_most &&
               (r->channel==BOOST || r->channel==RPM || r->channel==PRESSURE || r->channel==AFR)) {
                /* Reserve two RPM turns and one each for pressure, AFR and boost
                 * per six exchanges on a busy link. Slower gauges share the
                 * remaining capacity. Less crowded pages can poll sooner. */
                unsigned budget=(r->channel==RPM ? MOST_RPM_TURNS : MOST_SCALAR_TURNS)*most_read_ms;
                unsigned minimum=r->channel==RPM ? 750 : 1200;
                if(budget<minimum) budget=minimum;
                uint64_t age=now-(last[i]?last[i]:started);
                if(age>=budget) { needs_turn=1; score=1+age-budget; }
                /* Shift lights need at least the original one-in-three turn
                 * guarantee even when the MOST exchange is fast. */
                if(sample.page==OVERVIEW_PAGE && r->channel==RPM &&
                   !((previous_read|penultimate_read)&BIT(RPM))) needs_turn=2;
            }
            if(needs_turn>reserved_selected || (needs_turn==reserved_selected && score>best)) {
                selected=(int)i; chassis=0; best=score; reserved_selected=needs_turn;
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
            const int group_sweeps=!(*disabled_groups & cylinder_page) && confirmed_groups;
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
        const int continuing=watch_follow>=0 || watch_cylinder;
        const int visible_sweep=sample.page==IGNITION_PAGE && !grouped && next_cylinder!=CYL1;
        const int idle=!best && visible_due>=now+watch_cost;
        /* Overview with separate reads already shares its third turn
         * between all other gauges; it only lends idle gaps. */
        const int lend=now>=busy_lend_at && !(sample.page==0 && !grouped);
        const int spare=background>=0 && !reserved_selected && !visible_sweep &&
            (continuing || idle || lend || cylinder_turn);
        if(spare && !continuing && !idle && !cylinder_turn) busy_lend_at=now+busy_lend_ms;
        if(!spare && !best) {
            /* A due watch read that does not fit waits for the visible read. */
            const uint64_t until=background>=0 ? visible_due : earliest;
            const unsigned wait=until>now ? (unsigned)(until-now) : 0;
            poll(NULL,0,wait<20?(int)wait:20);
            continue;
        }
        uint64_t read_channels=spare || chassis ? 0 : BIT(channels[selected].channel);
        if(spare) {
            const struct scalar *r=channels+background;
            int swept=0;
            read_channels=BIT(r->channel);
            if(r->channel==CYL1 && !(*disabled_groups & cylinder_page) && confirmed_groups) {
                const uint64_t cylinders=fast_group(IGNITION_PAGE);
                int result=read_fast_group(link,cylinders,&sample,watch_last,now);
                if(result<=0) {
                    /* The same rule as the Cylinder page's own group. */
                    if(result==0 || !(confirmed_groups & cylinder_page)) *disabled_groups |= cylinder_page;
                    if(result<0) goto link_lost;
                    watch_cylinder=watch_sweeps=0;
                    watch_sweep_due=now+watch_sweep_interval(subscription->full_load,sweep_ms);
                    continue;
                }
                confirmed_groups |= cylinder_page;
                read_channels=cylinders;
                const uint64_t completed=bd_mono_ms();
                sweep_ms=(unsigned)(completed-now);
                ignition.seen=0;
                if((sample.valid & cylinders)==cylinders && completed-now<=IGNITION_SWEEP_MS) {
                    for(unsigned ch=CYL1;ch<=CYL6;++ch)
                        record_cylinder(&ignition,&sample,ch,ch==CYL1?now:completed);
                } else sample.ignition.time=0;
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
                    watch_sweep_due=now+watch_sweep_interval(subscription->full_load,sweep_ms);
                }
            }
            watch_follow=r->channel==PRESSURE && (hidden & BIT(RPM)) ? channel_index(RPM) : -1;
            const uint64_t elapsed=bd_mono_ms()-now;
            watch_cost=watch_cost ? (3*watch_cost+elapsed+2)/4 : elapsed;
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
            if(grouped && (group & BIT(r->channel))) {
                int result=read_fast_group(link,group,&sample,last,now);
                if(result<=0) {
                    /* Some gateways drop the socket on unsupported requests.
                     * Remember this page even across reconnects and page changes. */
                    if(result==0 || !(confirmed_groups & page_bit)) *disabled_groups |= page_bit;
                    if(result<0) goto link_lost;
                    continue;
                }
                read_channels=group;
                confirmed_groups |= page_bit;
                /* Compare with the measured cost of polling the same channels.
                 * Stop grouping after three expensive replies. Relearn timing
                 * on each new link, keeping protocol refusals separate. */
                uint64_t completed=bd_mono_ms(),elapsed=completed-now;
                if(sample.page==IGNITION_PAGE) {
                    /* A grouped reply has no per-DID acquisition times. Bound
                     * the maximum skew by the entire exchange duration. */
                    ignition.seen=0;
                    if((sample.valid & group)==group && elapsed<=IGNITION_SWEEP_MS) {
                        for(unsigned ch=CYL1;ch<=CYL6;++ch)
                            record_cylinder(&ignition,&sample,ch,ch==CYL1?now:completed);
                    } else sample.ignition.time=0;
                }
                uint64_t separate=0;
                int measured=1;
                for(unsigned ch=0;ch<CHANNELS;++ch) {
                    if(!(group & BIT(ch))) continue;
                    separate+=single_cost[ch];
                    if(!single_cost[ch]) measured=0;
                }
                uint64_t group_only_values=sample.valid & group & ~single_values;
                int lost_cylinder=sample.page==IGNITION_PAGE && (single_values & group & ~sample.valid);
                int costly=measured && elapsed>=40 && 10*elapsed>=9*separate;
                if(!group_only_values && (costly || lost_cylinder)) {
                    if(++slow_groups>=3) costly_pages |= page_bit;
                } else slow_groups=0;
            } else {
                sample.valid &= ~BIT(r->channel);
                int pump=sample.page==OIL_PAGE ? pump_test_index(r->channel) : -1;
                int n=query(link,r->target,r->service,r->id,data,pump>=0 ? &sample.pump_test[pump] : NULL);
                if(n<0) {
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
                if(!on_most && (read_channels & (fast_group(0)|fast_group(IGNITION_PAGE)))) {
                    /* A negative reply still took a slot. Keep value coverage
                     * separate so timing never removes a grouped-only gauge. */
                    uint64_t elapsed=bd_mono_ms()-now;
                    if(!elapsed) elapsed=1; /* sub-millisecond reply */
                    uint64_t *cost=&single_cost[r->channel];
                    *cost=*cost ? (3*(*cost)+elapsed+2)/4 : elapsed;
                    single_values=(single_values & ~read_channels) | (sample.valid & read_channels);
                }
                if(r->channel>=CYL1 && r->channel<=CYL6) {
                    record_cylinder(&ignition,&sample,r->channel,bd_mono_ms());
                    next_cylinder=r->channel==CYL6 ? CYL1 : r->channel+1;
                    if(r->channel==CYL6) sweep_finished=bd_mono_ms();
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
        if(on_most && read_channels) {
            unsigned elapsed=(unsigned)(sample.time-now);
            most_read_ms=most_read_ms ? (3*most_read_ms+elapsed+2)/4 : elapsed;
        }
        sample.updated=read_channels;
        for(unsigned i=0;i<COUNT(channels);++i) {
            const uint64_t bit=BIT(channels[i].channel);
            /* Poll cadence follows request starts. Scalar freshness follows
             * receipt, including when a valid reply took most of its timeout. */
            if(read_channels & sample.valid & bit) received_at[i]=sample.time;
            unsigned ttl=channels[i].interval*3;
            if(sample.time-received_at[i]>(ttl<1800?1800:ttl)) sample.valid &= ~bit;
        }
        update_wheels(&sample,records,sample.time);
        if(on_most) sample.recent_tires |= SNAPSHOT_DME_MOST;
        if(write(1,&sample,sizeof sample)!=sizeof sample) return COLLECT_STOP;
        /* A watch value is valid only in the snapshot of its own read, so
         * every other snapshot still carries exactly the page's channels. */
        sample.valid &= ~hidden;
        if(!reported) { trace_event("SupraLink snapshot published\n"); reported=1; }
    }
    return COLLECT_STOP;

link_lost:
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
    return COLLECT_RETRY;
}
#ifdef SUPRALINK_INSTALLER_GATEWAY
static int read_gateway(const char *path,unsigned char ip[4]) {
    FILE *file=fopen(path,"rb");
    if(!file) return 0;
    char text[20];
    size_t count=fread(text,1,sizeof text,file);
    fclose(file);
    return count<sizeof text && parse_installer_gateway(text,(unsigned)count,ip);
}

/* The Windows installer writes the gateway into SupraLink's own folder, and
 * iDriveDeck's installer shares one file under ID5. An install with neither,
 * such as the NBTApps package, uses the installer's default Ethernet address. */
static const char *installer_host(char host[16]) {
    static const char *const files[]={SUPRALINK_APP_DIR "gateway-ip.txt","/var/opt/hmi/data/ID5/gateway-ip.txt"};
    unsigned char ip[4];
    for(unsigned i=0;i<COUNT(files);++i) {
        if(!read_gateway(files[i],ip)) continue;
        snprintf(host,16,"%u.%u.%u.%u",ip[0],ip[1],ip[2],ip[3]);
        return host;
    }
    return SUPRALINK_DEFAULT_GATEWAY;
}
#endif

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
    trace_event("SupraLink collector started\n");
    struct diag_link_cfg cfg={NULL,6801,DIAG_PREFER_MOST,DIAG_LOOP,"supralink",0};
    if(argc>1 && strcmp(argv[1],"--transport")) return 2;
    if(argc>=2 && !strcmp(argv[1],"--transport")) {
        if(argc!=3) return 2;
        if(!strcmp(argv[2],"most")) cfg.transport=DIAG_MOST;
        else if(!strcmp(argv[2],"hsfz")) cfg.transport=DIAG_HSFZ;
        else if(strcmp(argv[2],"auto")) return 2;
    }
#if defined(SUPRALINK_INSTALLER_GATEWAY)
    char host[16];
#elif defined(VEHICLE_GATEWAY_BYTES)
    char host[16];
    const unsigned char ip[]={VEHICLE_GATEWAY_BYTES};
    snprintf(host,sizeof host,"%u.%u.%u.%u",ip[0],ip[1],ip[2],ip[3]);
    cfg.host=host;
#else
    cfg.port=46801;
#ifdef SUPRALINK_EMULATOR
    cfg.host="160.48.199.253";
#else
    cfg.host="127.0.0.1";
#endif
#endif
    struct page_subscription subscription={0};
    unsigned link_generation=0,disabled_groups=0;
    struct most_probe probe={0};
    probe.usable=pthread_mutex_init(&probe.lock,NULL)==0;
    uint64_t chassis_retry_at=0;
    struct diag_link link;
    int status=0;
    diag_link_signals();
    diag_link_init(&link,&cfg);
    while(diag_running && getppid()==parent) {
#ifdef SUPRALINK_INSTALLER_GATEWAY
        if(link.fd<0 && !link.on_most && link.cfg.transport!=DIAG_MOST)
            link.cfg.host=installer_host(host);
#endif
        if(diag_link_up(&link)) {
            if(link.on_most && link.cfg.transport==DIAG_PREFER_MOST) fputs("transport: MOST\n",stderr);
            trace_event("SupraLink telemetry connected\n");
            int result=collect(&link,parent,&subscription,++link_generation,&disabled_groups,
                               &probe,&chassis_retry_at);
            int switched=finish_probe(&probe,&link);
            if(result==COLLECT_STOP) break;
            if(switched || result==COLLECT_RESTORED) continue;
            if(link.cfg.transport==DIAG_MOST && diag_link_lost(&link)) { status=1; break; }
            diag_link_drop(&link);
            if(result==COLLECT_CHASSIS_FAILED) continue;
        }
        if(diag_running) poll(NULL,0,500);
    }
    diag_link_close(&link);
    return status;
}
