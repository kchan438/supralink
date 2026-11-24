#ifndef SUPRALINK_BRAKE_SETUP_H
#define SUPRALINK_BRAKE_SETUP_H
#include "dashboard.h"

struct BrakeRange {
    int released, pressed;  // DSC counts of 0.01 mm.
    bool usable() const {
        return released>=-32767 && pressed<=32766 && pressed>=-32767 &&
               released<=32766 && pressed-released>=100;
    }
    unsigned image(const snapshot& s,uint64_t now) const {
        if(!usable() || !hasTravel(s,now)) return 53300;
        double fraction=(s.value[BRAKE]*100-released)/(pressed-released);
        int pixels=fraction<=0?0:fraction>=1?297:int(fraction*297+.5);
        return 53301+pixels;
    }
    static bool hasTravel(const snapshot& s,uint64_t now) {
        return (s.valid&BIT(BRAKE)) && s.brake_read && s.brake_read<=now && now-s.brake_read<=500;
    }
};

struct BrakeSetup {
    // These values select the corresponding card in the native image archive.
    enum Card { Closed, Release, Press, NoSpeed, Moving, NoTravel, TooShort, WriteFailed, Saved };
    Card stage, error;
    int zero;
    uint64_t zeroTime;
    BrakeSetup():stage(Closed),error(Closed),zero(0),zeroTime(0) {}
    void begin() { stage=Release; error=Closed; zeroTime=0; }
    void close() { stage=Closed; }
    static int counts(double mm) { return int(mm*100+(mm<0?-.5:.5)); }
    Card card(const snapshot& s,uint64_t now) {
        if(stage==Closed || stage==Saved) return stage;
        Card blocked=Closed;
        if(!(s.valid&BIT(SPEED)) || !s.speed_read || s.speed_read>now || now-s.speed_read>2500) blocked=NoSpeed;
        else if(s.value[SPEED]!=0) blocked=Moving;
        else if(!BrakeRange::hasTravel(s,now)) blocked=NoTravel;
        if(blocked!=Closed) { begin(); return blocked; }
        if(error==TooShort && counts(s.value[BRAKE])-zero>=100) error=Closed;
        return error==Closed?stage:error;
    }
    // Return a candidate only after two separate, stationary measurements.
    bool capture(const snapshot& s,uint64_t now,BrakeRange& candidate) {
        if(stage==Saved) { close(); return false; }
        Card shown=card(s,now);
        if(shown==Release) {
            zero=counts(s.value[BRAKE]); zeroTime=s.brake_read; stage=Press;
        } else if(shown==Press || shown==TooShort || shown==WriteFailed) {
            candidate.released=zero; candidate.pressed=counts(s.value[BRAKE]);
            if(candidate.usable() && s.brake_read>zeroTime) return true;
            error=TooShort;
        }
        return false;
    }
    void saved(bool ok) { if(ok) stage=Saved; else error=WriteFailed; }
};
#endif
