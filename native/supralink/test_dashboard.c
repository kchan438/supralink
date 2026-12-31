#include "dashboard.h"
#include "installer_gateway.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Expected intervals are deliberately independent of the scheduler constants. */
static void check_most_interval(unsigned page,unsigned channel,unsigned expected_ms) {
    assert(page_channels(page) & BIT(channel));
    for(unsigned i=0;i<sizeof channels/sizeof channels[0];++i) {
        if(channels[i].channel!=channel) continue;
        unsigned actual_ms=most_interval(page,channels+i);
        if(actual_ms!=expected_ms)
            fprintf(stderr,"MOST page %u DID %04X: expected %u ms, got %u ms\n",
                    page,channels[i].id,expected_ms,actual_ms);
        assert(actual_ms==expected_ms);
        return;
    }
    assert(0 && "Missing MOST channel definition");
}

static void check_most_polling_targets(void) {
    check_most_interval(OVERVIEW_PAGE,BOOST,20);
    check_most_interval(OVERVIEW_PAGE,RPM,20);
    check_most_interval(OVERVIEW_PAGE,PRESSURE,20);
    check_most_interval(OVERVIEW_PAGE,AFR,50);
    check_most_interval(INTAKE_PAGE,BOOST,50);
    check_most_interval(INTAKE_PAGE,RPM,50);
    check_most_interval(INTAKE_PAGE,MANIFOLD,33);
    check_most_interval(INTAKE_PAGE,AFR,50);
    check_most_interval(INTAKE_PAGE,RAIL_ACTUAL,50);
    check_most_interval(INTAKE_PAGE,RAIL_TARGET,50);
    check_most_interval(INTAKE_PAGE,FUEL_FLOW,50);
    check_most_interval(OIL_PAGE,RPM,20);
    check_most_interval(OIL_PAGE,PRESSURE,20);
    check_most_interval(G_METER_PAGE,RPM,20);
    check_most_interval(G_METER_PAGE,PRESSURE,20);
    check_most_interval(TRACKDAY_PAGE,RPM,20);
    check_most_interval(TRACKDAY_PAGE,PRESSURE,20);
    check_most_interval(TRACKDAY_PAGE,OIL,1000);
    check_most_interval(TRACKDAY_PAGE,COOLANT,1000);
    check_most_interval(TRACKDAY_PAGE,TRANS,1000);
}

int main(void) {
    check_most_polling_targets();
    /* The native body gesture serves both display modes. */
    assert(swipe_page(4,0,5)==4 && swipe_page(0,2,5)==0);
    assert(swipe_page(4,0,6)==5 && swipe_page(5,0,6)==5);
    assert(swipe_page(5,2,6)==4 && swipe_page(3,1,6)==3);
#if !defined(SUPRALINK_INSTALLER_GATEWAY) && !defined(VEHICLE_GATEWAY_BYTES) && !defined(SUPRALINK_EMULATOR)
    const struct enet_target standby=gateway_target();
    assert(standby.ip[0]==127 && standby.ip[3]==1 && standby.source==ENET_CONFIGURED);
#endif
    /* Acceleration comes from CDS. The worker only reads these two DME channels here. */
    assert(page_channels(G_METER_PAGE)==(BIT(RPM)|BIT(PRESSURE)));
    assert(page_channels(TRACKDAY_PAGE)==(BIT(RPM)|BIT(PRESSURE)|BIT(OIL)|BIT(COOLANT)|BIT(TRANS)));
    assert(page_channels(INTAKE_PAGE)==(BIT(INTAKE)|BIT(OUTSIDE)|BIT(MANIFOLD)|BIT(BOOST)|BIT(RPM)|
           BIT(AFR)|BIT(PRE_THROTTLE)|BIT(FUEL_TEMP)|BIT(FUEL_FLOW)|BIT(RAIL_ACTUAL)|BIT(RAIL_TARGET)));
    assert(LAST_PAGE==TRACKDAY_PAGE && LAST_COLLECTOR_PAGE==TRACKDAY_PAGE && TRACKDAY_PAGE==5);
    assert((page_channels(OIL_PAGE) & (BIT(TURBO_PUMP_ACTUAL)|BIT(TURBO_PUMP_CURRENT)|
           BIT(TURBO_PUMP_TARGET)|BIT(RADIATOR_FAN_REQUEST))) ==
           (BIT(TURBO_PUMP_ACTUAL)|BIT(TURBO_PUMP_CURRENT)|BIT(TURBO_PUMP_TARGET)|BIT(RADIATOR_FAN_REQUEST)));
    unsigned char block[13]={0};
    double decoded;
    for(unsigned i=0;i<sizeof channels/sizeof channels[0];++i) {
        const struct scalar *r=channels+i;
        if(r->id==0x4521) {
            assert(r->channel==FUEL_FLOW && r->bytes==2);
            unsigned char flow[]={0,123};
            assert(scalar_value(r,flow,2,&decoded) && decoded==12.3);
            assert(!scalar_value(r,flow,1,&decoded));
            flow[1]=0;
            assert(scalar_value(r,flow,2,&decoded) && decoded==0);
            flow[0]=flow[1]=255;
            assert(!scalar_value(r,flow,2,&decoded));
        }
        if(r->channel==RAIL_ACTUAL || r->channel==RAIL_TARGET) {
            assert(page_interval(INTAKE_PAGE,r,0)==250);
        }
        if(r->channel==TURBO_PUMP_ACTUAL || r->channel==TURBO_PUMP_CURRENT) {
            block[5]=0; block[2]=255;
            assert(!scalar_value(r,block,12,&decoded));
            if(r->channel==TURBO_PUMP_ACTUAL) assert(scalar_value(r,block,13,&decoded) && decoded==0);
            else assert(!scalar_value(r,block,13,&decoded));
            block[5]=81; block[2]=15;
            assert(scalar_value(r,block,13,&decoded) && decoded==(r->channel==TURBO_PUMP_ACTUAL?81:3));
        }
        if(r->channel==RADIATOR_FAN_REQUEST) {
            unsigned char fan[2]={0x13,0x88};
            assert(scalar_value(r,fan,2,&decoded) && decoded==50);
            fan[0]=0xff;
            assert(!scalar_value(r,fan,2,&decoded));
        }
    }
    unsigned char ip[4];
    const char selected[]="169.254.76.53\r\n";
    assert(parse_installer_gateway(selected,sizeof selected-1,ip));
    assert(ip[0]==169 && ip[1]==254 && ip[2]==76 && ip[3]==53);
    const char *invalid[]={"","169.254.76","169.254.76.256","127.0.0.1","1.2.3.4\nx","1.2.3.04"};
    for(unsigned i=0;i<sizeof invalid/sizeof invalid[0];++i)
        assert(!parse_installer_gateway(invalid[i],strlen(invalid[i]),ip));
    /* An install without a gateway file falls back to the installer's default. */
    assert(parse_installer_gateway(SUPRALINK_DEFAULT_GATEWAY,strlen(SUPRALINK_DEFAULT_GATEWAY),ip));
    unsigned char tire[24]={0};
    tire[4]=0x11; tire[5]=9; tire[6]=46; tire[7]=75;
    struct wheel_values values={0};
    assert(wheel(tire,24,&values)==1 && values.has_pressure && values.has_temperature && values.celsius==25);
    assert(wheel(tire,23,&values)==-1);
    tire[4]=0xff; assert(wheel(tire,24,&values)==-1);
    tire[4]=0x11; tire[17]=1; assert(wheel(tire,24,&values)==1);
    for(unsigned set=0;set<=12;++set) for(unsigned corner=0;corner<4;++corner) {
        tire[4]=(unsigned char)(16*set+corner);
        assert(wheel(tire,24,&values)==(int)corner);
    }
    tire[4]=0x11; tire[17]=0; tire[18]=2; assert(wheel(tire,24,&values)==-1);
    tire[18]=0; tire[5]=0x17; tire[6]=0x70; tire[7]=201;
    assert(wheel(tire,24,&values)==1 && values.has_pressure && !values.has_temperature);
    tire[6]=0x71;
    assert(wheel(tire,24,&values)==-1);
    tire[7]=200;
    assert(wheel(tire,24,&values)==1 && !values.has_pressure && values.has_temperature && values.celsius==150);
    tire[5]=0; tire[6]=0; tire[7]=0;
    assert(wheel(tire,24,&values)==1 && !values.has_pressure && values.has_temperature && values.celsius==-50);
    double c;
    for(unsigned i=0;i<sizeof channels/sizeof channels[0];++i) {
        assert(!scalar_value(channels+i,tire,channels[i].bytes-1,&c));
        if(channels[i].channel==OIL) {
            for(unsigned raw=254;raw<=256;++raw) {
                unsigned char encoded[2]={(unsigned char)(raw>>8),(unsigned char)raw};
                assert(scalar_value(channels+i,encoded,2,&c) && c==raw*.75-48);
            }
        }
        if(channels[i].channel==INTAKE) {
            unsigned char missing=255;
            assert(!scalar_value(channels+i,&missing,1,&c));
        }
    }
    puts("PASS: fixed MOST polling targets, shift lights, independent wheel fields and scalar lengths");
    return 0;
}
