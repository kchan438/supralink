#ifndef SUPRALINK_BOOST_PEAK_H
#define SUPRALINK_BOOST_PEAK_H

struct BoostPeak {
    double value;
    BoostPeak(): value(0) {}

    // The gauge displays tenths of a PSI. Normalize both signs of displayed zero.
    static double displayPsi(double psi) {
        return psi > -0.05 && psi < 0.05 ? 0.0 : psi;
    }
    void reset(bool valid,double psi) {
        value=valid ? displayPsi(psi) : 0.0;
    }
    void observe(double psi) {
        double reading=displayPsi(psi);
        if(reading && (!value || reading>value)) value=reading;
    }
};

#endif
