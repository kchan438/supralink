#ifndef SUPRALINK_BOOST_PEAK_H
#define SUPRALINK_BOOST_PEAK_H

struct BoostPeak {
    double value;
private:
    double halfStepPsi;
public:
    BoostPeak(): value(0),halfStepPsi(0.05) {}

    // Retain raw PSI for a qualifying peak. Display resolution is 0.1 PSI or 0.01 bar.
    void setMetric(bool metric) {
        halfStepPsi=metric ? 0.005*14.5038 : 0.05;
        value=displayPsi(value);
    }
    double displayPsi(double psi) const {
        return psi > -halfStepPsi && psi < halfStepPsi ? 0.0 : psi;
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
