#include <assert.h>
#include <stdio.h>
#include "factory_tires.h"

static int near(double a,double b) { return a-b<.001 && b-a<.001; }
int main(void) {
    struct factory_tires f={0};
    struct snapshot primary={0}, result;
    uint8_t units[12]={0}, status[]={0,0,0xa0,0,0};
    uint8_t pressure[]={1,84,1,85,0xff,0xfc,1,88}; /* 34.0, 34.1, unavailable, 34.4 psi */
    uint8_t temp[]={0,72,0,104,0,126,0xff,0xfe};   /* 32, 64, 86 F, unavailable */
    units[7]=3; units[3]=2;
    factory_report(&f,TPM_UNITS,12,units,12,100);
    factory_report(&f,TPM_STATUS,12,status,5,100);
    factory_report(&f,TPM_PRESSURE,12,pressure,8,101);
    factory_report(&f,TPM_TEMPERATURE,12,temp,8,101);
    primary.time=100; put(&primary,RPM,2000);
    select_tire_source(&result,&primary,&f,120);
    assert(!hsfz_tire_fields(&primary,120) && result.value[FL_P]==34 && result.value[RPM]==2000);
    put(&primary,FL_P,33); put(&primary,RR_T,21);
    select_tire_source(&result,&primary,&f,120);
    assert(hsfz_tire_fields(&primary,120)==(BIT(FL_P)|BIT(RR_T)));
    assert(result.value[FL_P]==33 && (result.valid&BIT(FL_T)) && result.value[FL_T]==0);
    assert(near(result.value[FR_P],34.1) && result.value[RR_T]==21);
    select_tire_source(&result,&primary,&f,1901);
    assert(result.value[FL_P]==34 && near(result.value[FR_P],34.1) && near(result.value[RR_P],34.4));
    assert(result.value[FL_T]==0 && near(result.value[RL_T],30));
    assert(!(result.valid&(BIT(RPM)|BIT(RL_P)|BIT(RR_T))));
    primary.time=1902; primary.recent_tires=SNAPSHOT_DME_MOST;
    select_tire_source(&result,&primary,&f,1902);
    assert(result.value[FL_P]==34 && result.value[RPM]==2000 && !result.recent_tires);
    primary.recent_tires=0;
    select_tire_source(&result,&primary,&f,1902);
    assert(result.value[FL_P]==33 && result.value[RR_T]==21);
    for(unsigned ch=FL_P;ch<=RR_T;++ch) put(&primary,ch,77);
    assert(hsfz_tire_fields(&primary,1902)==WHEEL_BITS);
    select_tire_source(&result,&primary,&f,1902);
    assert(result.valid==primary.valid && result.value[FL_P]==77 && result.value[FR_T]==77);
    primary.page=1;
    select_tire_source(&result,&primary,&f,1902);
    assert(!hsfz_tire_fields(&primary,1902) && result.value[FL_P]==34 && !(result.valid&BIT(RR_T)));
    primary.page=0;
    primary.time=0;
    units[3]=1; units[7]=2;
    factory_report(&f,TPM_UNITS,12,units,12,1903);
    select_tire_source(&result,&primary,&f,1903); assert(!result.valid);
    uint8_t kpa[]={9,96,9,106,9,116,9,126}; /* 240..243 kPa */
    factory_report(&f,TPM_PRESSURE,12,kpa,8,1904);
    factory_report(&f,TPM_TEMPERATURE,12,temp,8,1904);
    select_tire_source(&result,&primary,&f,1904);
    assert(near(result.value[FL_P],34.809057) && result.value[FL_T]==32);
    units[7]=1; factory_report(&f,TPM_UNITS,12,units,12,1905);
    uint8_t bar[]={0,24,0,25,0xff,0xfe,0xff,0xff};
    factory_report(&f,TPM_PRESSURE,12,bar,8,1906);
    select_tire_source(&result,&primary,&f,1906);
    assert(near(result.value[FL_P],34.809057) && !(result.valid&(BIT(RL_P)|BIT(RR_P))));
    factory_report(&f,TPM_PRESSURE,1,NULL,0,1907); /* echoed Get */
    factory_report(&f,TPM_TEMPERATURE,12,temp,7,1907);
    select_tire_source(&result,&primary,&f,1907); assert(result.valid==(BIT(FL_P)|BIT(FR_P)));
    status[2]=0x60; factory_report(&f,TPM_STATUS,12,status,5,1908);
    select_tire_source(&result,&primary,&f,1908); assert(!result.valid);
    status[2]=0xa0; factory_report(&f,TPM_STATUS,12,status,5,1909);
    select_tire_source(&result,&primary,&f,1909); assert(!result.valid);
    factory_report(&f,TPM_PRESSURE,12,bar,8,1910);
    factory_report(&f,TPM_PRESSURE,15,NULL,0,1911);
    select_tire_source(&result,&primary,&f,1911); assert(!result.valid);
    units[7]=0; factory_report(&f,TPM_UNITS,12,units,12,2000);
    factory_report(&f,TPM_PRESSURE,12,bar,8,2002);
    factory_report(&f,TPM_TEMPERATURE,12,temp,8,2002);
    select_tire_source(&result,&primary,&f,2002); assert(result.valid==(BIT(FL_T)|BIT(FR_T)|BIT(RL_T)));
    select_tire_source(&result,&primary,&f,5503); assert(!result.valid);
    /* Fresh status/units and temperature reports cannot refresh an expired pressure report. */
    units[7]=3;
    factory_report(&f,TPM_UNITS,12,units,12,6000);
    factory_report(&f,TPM_STATUS,12,status,5,6000);
    factory_report(&f,TPM_PRESSURE,12,pressure,8,6000);
    factory_report(&f,TPM_TEMPERATURE,12,temp,8,6100);
    factory_report(&f,TPM_UNITS,12,units,12,9000);
    factory_report(&f,TPM_STATUS,12,status,5,9000);
    select_tire_source(&result,&primary,&f,9501);
    assert(result.valid==(BIT(FL_T)|BIT(FR_T)|BIT(RL_T)));
    pressure[1]=77; /* 0x014d = 333 tenths of a PSI. */
    factory_report(&f,TPM_PRESSURE,12,pressure,8,9601);
    select_tire_source(&result,&primary,&f,9601);
    assert(result.valid==(BIT(FL_P)|BIT(FR_P)|BIT(RR_P)));
    assert(result.value[FL_P]==33.3); /* Exactly at the user-entered high limit. */
    puts("Factory tire source selection, conversion, expiry and recovery passed.");
    return 0;
}
