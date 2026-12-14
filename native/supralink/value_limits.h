#ifndef SUPRALINK_VALUE_LIMITS_H
#define SUPRALINK_VALUE_LIMITS_H
// Warning thresholds shared by the Home readouts, the topic pages, the drive
// peaks and the warning markers, so a value turns the same colour wherever it
// is shown. Bands follow readout.h colors[] and the topic inks:
// 1 blue, 2 green, 3 amber, 4 red, 5 white.
//
// Settings holds the limits the driver can change under Options > Warning
// limits; the remaining limits are fixed. Temperatures are Celsius, pressures
// PSI and ignition deviations degrees crank angle.
namespace limits {
struct Settings {
    double oilHotC, coolantHotC, transHotC;
    double intakeCautionC, intakeHotC;
    double oilReservePsi;
    double knockCautionDeg, knockCriticalDeg;
};
inline Settings defaults() {
    // Intake: heat soak from 50 °C, critical above 150 °F. Oil pressure: amber
    // within 5 PSI of the calculated minimum. Ignition: amber at 3°, red at 6°
    // from the cylinder median.
    const Settings s={125,115,120,50,(150-32)/1.8,5,3,6};
    return s;
}
inline Settings& current() {
    static Settings s=defaults();
    return s;
}

// Fixed limits. Fluids are cold below 80 °C and the cold zone starts at 20 °C;
// the hot zone of a bar spans 20 °C above the limit.
const double COLD_C=80, COLD_SCALE_C=20, HOT_SPAN_C=20;
const double RADIATOR_HOT_C=(220-32)/1.8;
const double OIL_PRESSURE_FLOOR_PSI=21.8;   // 1.5 bar
const double OUTSIDE_ICE_C=3;               // as on the BMW cluster
const double OUTSIDE_HOT_C=35;

// Calculated minimum oil pressure in PSI for engine speed and oil temperature.
// Cold oil is thicker and raises the pressure by itself, so it needs no
// surcharge: with one, a B58 idling cold at its normal 2.5 bar sat at the
// amber edge. Hot oil lowers the minimum.
inline double oilPressureFloor(double rpm,double oilC) {
    const double r=rpm<0?0:rpm>6500?6500:rpm;
    const double floor=18+r*.007+(oilC>=120?-5:oilC>=110?-2:0);
    return floor<18?18:floor>62?62:floor;
}
// Oil, coolant and gearbox: blue while cold, green in the working window, red when hot.
inline unsigned fluid(double celsius,double hot) {
    return celsius<COLD_C?1:celsius<=hot?2:4;
}
inline unsigned oilPressure(double psi,bool modelled,double margin,unsigned normal) {
    if(psi<OIL_PRESSURE_FLOOR_PSI || (modelled && margin<0)) return 4;
    if(modelled && margin<current().oilReservePsi) return 3;
    return normal;
}
inline unsigned oilMargin(double margin) {
    return margin<0?4:margin<current().oilReservePsi?3:2;
}
inline unsigned intake(double celsius,unsigned normal) {
    return celsius>current().intakeHotC?4:celsius>=current().intakeCautionC?3:normal;
}
inline unsigned outside(double celsius,unsigned normal) {
    return celsius<=OUTSIDE_ICE_C?1:celsius>=OUTSIDE_HOT_C?3:normal;
}
inline unsigned radiator(double celsius) { return celsius>RADIATOR_HOT_C?4:2; }
// Deviation of one cylinder's ignition angle from the median of a sweep.
inline unsigned ignition(double deviation) {
    const double d=deviation<0?-deviation:deviation;
    return d>=current().knockCriticalDeg?4:d>=current().knockCautionDeg?3:1;
}
}
#endif
