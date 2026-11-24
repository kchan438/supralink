#include "dashboard.h"
#include "installer_gateway.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    const struct tire_profile all[]={
#define TIRE_PROFILE(i,id,name,normal,hot,cooldown) {id,name,normal,hot,cooldown},
#include "tire_profiles.inc"
#undef TIRE_PROFILE
    };
    const struct tire_profile *pilot=0;
    for(unsigned i=0;i<sizeof all/sizeof all[0];++i)
        if(!strcmp(all[i].id,"michelin-pilot-sport-4-s")) pilot=&all[i];
    assert(pilot);
    struct snapshot displayed={0};
    const double parked_c[]={17,17,16,15};
    for(unsigned i=0;i<4;++i) {
        put(&displayed,FL_T+2*i,parked_c[i]);
        struct tire_style cached=tire_style_for(&displayed,i,pilot);
        assert(cached.band==1 && cached.image==51901);
        displayed.recent_tires |= 1u<<i;
        struct tire_style fresh=tire_style_for(&displayed,i,pilot);
        assert(fresh.band==1 && fresh.image==51901);
    }
    for(unsigned i=0;i<4;++i) {
        const double c[]={34,35,60,70};
        put(&displayed,FL_T,c[i]);
        displayed.recent_tires=0;
        assert(tire_style_for(&displayed,0,pilot).band==i+1);
        assert(tire_style_for(&displayed,0,pilot).image==51901+i);
        displayed.recent_tires=1;
        assert(tire_style_for(&displayed,0,pilot).image==51901+i);
    }
    displayed.valid=0;
    assert(tire_style_for(&displayed,0,pilot).band==0 && tire_style_for(&displayed,0,pilot).image==51900);
    for(unsigned p=0;p<sizeof all/sizeof all[0];++p) {
        const double test[]={all[p].normal-.1,all[p].normal,all[p].hot,all[p].cooldown};
        for(unsigned band=0;band<4;++band) for(unsigned wheel=0;wheel<4;++wheel) {
            put(&displayed,FL_T+2*wheel,test[band]);
            assert(tire_style_for(&displayed,wheel,&all[p]).band==band+1);
        }
    }
    unsigned char ip[4];
    const char selected[]="169.254.76.53\r\n";
    assert(parse_installer_gateway(selected,sizeof selected-1,ip));
    assert(ip[0]==169 && ip[1]==254 && ip[2]==76 && ip[3]==53);
    const char *invalid[]={"","169.254.76","169.254.76.256","127.0.0.1","1.2.3.4\nx","1.2.3.04"};
    for(unsigned i=0;i<sizeof invalid/sizeof invalid[0];++i)
        assert(!parse_installer_gateway(invalid[i],strlen(invalid[i]),ip));
    assert(lights(1500,0)==0 && lights(4500,0)==0);
    assert(lights(5000,0)==3 && lights(6250,0)==10);
    assert(lights(6499,0)==11 && lights(6500,0)==14);
    assert(lights(6500,250)==13 && lights(7000,500)==14);
    unsigned char tire[24]={0};
    tire[4]=0x11; tire[5]=9; tire[6]=46; tire[7]=75;
    double psi,c;
    assert(wheel(tire,24,&psi,&c)==1 && c==25);
    assert(wheel(tire,23,&psi,&c)==-1);
    tire[4]=0xff; assert(wheel(tire,24,&psi,&c)==-1);
    tire[4]=0x11; tire[17]=1; assert(wheel(tire,24,&psi,&c)==1);
    for(unsigned set=0;set<=12;++set) for(unsigned corner=0;corner<4;++corner) {
        tire[4]=(unsigned char)(16*set+corner);
        assert(wheel(tire,24,&psi,&c)==(int)corner);
    }
    tire[17]=0; tire[18]=2; assert(wheel(tire,24,&psi,&c)==-1);
    for(unsigned i=0;i<sizeof channels/sizeof channels[0];++i) {
        assert(!scalar_value(channels+i,tire,channels[i].bytes-1,&c));
    }
    puts("PASS: solid tire colors for cached and fresh readings, shift lights, wheel records and scalar lengths");
    return 0;
}
