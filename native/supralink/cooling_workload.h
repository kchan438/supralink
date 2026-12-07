#ifndef SUPRALINK_COOLING_WORKLOAD_H
#define SUPRALINK_COOLING_WORKLOAD_H
// Cooling workload index, 0-100, from the readings of the Coolant page:
// coolant and radiator outlet temperature in Celsius, water pump target and
// actual speed, pump current in A and road speed in mph. The Coolant page
// shows it (topic_values.h) and the drive keeps its peak (drive_watch.h).
namespace cooling {
inline double fraction(double x,double lo,double hi) {
    const double f=(x-lo)/(hi-lo);
    return f<0?0:f>1?1:f;
}
inline double workload(double coolantC,double radiatorC,double target,double actual,double amps,double mph) {
    const double engine=coolantC*1.8+32, rad=radiatorC*1.8+32, delta=engine-rad;
    return fraction(engine,200,235)*35+fraction(rad,180,225)*20+(1-fraction(delta,8,35))*15+
           fraction(target>actual?target:actual,90,220)*15+fraction(amps,10,35)*10+
           fraction(engine,205,230)*(1-fraction(mph,10,55))*5;
}
}
#endif
