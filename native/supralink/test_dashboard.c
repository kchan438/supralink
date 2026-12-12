#include "dashboard.h"
#include "installer_gateway.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    /* Acceleration comes from CDS. The worker only reads these two DME channels here. */
    assert(page_channels(G_METER_PAGE)==(BIT(RPM)|BIT(PRESSURE)));
    assert(page_channels(INTAKE_PAGE)==(BIT(INTAKE)|BIT(OUTSIDE)|BIT(MANIFOLD)|BIT(BOOST)|BIT(RPM)|
           BIT(AFR)|BIT(PRE_THROTTLE)|BIT(FUEL_TEMP)|BIT(FUEL_FLOW)|BIT(RAIL_ACTUAL)|BIT(RAIL_TARGET)));
    assert(LAST_PAGE==G_METER_PAGE && G_METER_PAGE==4);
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
            for(int most=0;most<=1;++most)
                assert(page_interval(INTAKE_PAGE,r,0)*transport_interval_scale(INTAKE_PAGE,r->channel,most)==250);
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
    assert(lights(1500,0)==0 && lights(4500,0)==0);
    assert(lights(5000,0)==3 && lights(6250,0)==10);
    assert(lights(6499,0)==11 && lights(6500,0)==14);
    assert(lights(6500,250)==13 && lights(7000,500)==14);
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
    puts("PASS: shift lights, independent wheel fields and scalar lengths");
    return 0;
}
