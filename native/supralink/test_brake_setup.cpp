#include <assert.h>
#include <stdio.h>
#include "brake_setup.h"

static void reading(snapshot& s,uint64_t now,double mm,double speed) {
    put(&s,BRAKE,mm); s.brake_read=now;
    put(&s,SPEED,speed); s.speed_read=now;
}
int main() {
    snapshot s={};
    BrakeSetup setup;
    BrakeRange stored={0,0}, candidate={0,0};
    assert(stored.image(s,1000)==53300);
    setup.begin(); assert(setup.card(s,1000)==BrakeSetup::NoSpeed);
    reading(s,1000,3.5,0);
    s.valid &= ~BIT(BRAKE);
    assert(setup.card(s,1000)==BrakeSetup::NoTravel && !setup.capture(s,1000,candidate));

    reading(s,1100,-.25,0); assert(!setup.capture(s,1100,candidate));
    assert(setup.stage==BrakeSetup::Press && !setup.capture(s,1100,candidate));
    reading(s,1200,.1,0); assert(!setup.capture(s,1200,candidate));
    assert(setup.card(s,1200)==BrakeSetup::TooShort);
    reading(s,1300,32,2); assert(setup.card(s,1300)==BrakeSetup::Moving);
    assert(setup.stage==BrakeSetup::Release);
    reading(s,1400,-.25,0); assert(!setup.capture(s,1400,candidate));
    reading(s,1500,31.75,0); assert(setup.capture(s,1500,candidate));
    assert(candidate.released==-25 && candidate.pressed==3175);
    setup.saved(false); assert(setup.card(s,1500)==BrakeSetup::WriteFailed && !stored.usable());
    assert(setup.capture(s,1500,candidate)); stored=candidate; setup.saved(true);
    assert(setup.card(s,1500)==BrakeSetup::Saved && !setup.capture(s,1500,candidate));
    assert(setup.stage==BrakeSetup::Closed);
    reading(s,1600,-.25,0); assert(stored.image(s,1600)==53301);
    reading(s,1700,15.75,0); assert(stored.image(s,1700)==53450);
    reading(s,1800,31.75,0); assert(stored.image(s,1800)==53598);
    reading(s,1900,40,0); assert(stored.image(s,1900)==53598);
    assert(stored.image(s,2401)==53300);
    s.valid &= ~BIT(BRAKE); assert(stored.image(s,1900)==53300);
    setup.begin(); reading(s,5000,0,0); s.speed_read=2000;
    assert(setup.card(s,5000)==BrakeSetup::NoSpeed);
    puts("PASS: parked calibration, independent timestamps, signed zero, failed save, partial travel and signal loss");
}
