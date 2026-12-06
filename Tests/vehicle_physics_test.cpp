#include "Engine/Physics/VehiclePhysics.h"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace meshy;

static bool flatGround(Vec3 origin,Vec3 direction,float maxDistance,VehicleGroundHit& hit) {
    if(direction.y>=-0.5f) return false;
    const float distance=origin.y/(-direction.y);
    if(distance<0.0f||distance>maxDistance) return false;
    hit.point={origin.x,0.0f,origin.z};
    hit.normal={0,1,0};
    hit.distance=distance;
    hit.friction=1.0f;
    return true;
}

int main() {
    VehiclePhysics vehicle;
    vehicle.reset({0.0f,0.85f,0.0f});
    for(int i=0;i<180;++i) vehicle.step(1.0f/60.0f,flatGround);
    const auto& settled=vehicle.state();
    int grounded=0;
    for(const auto& wheel:settled.wheels) if(wheel.inContact) ++grounded;
    assert(grounded==4);
    assert(settled.position.y>0.45f&&settled.position.y<1.4f);

    vehicle.setInput({1.0f,0.0f,0.0f,0.0f});
    for(int i=0;i<240;++i) vehicle.step(1.0f/60.0f,flatGround);
    assert(vehicle.state().speedKph>1.0f);
    assert(vehicle.state().engineRpm>=vehicle.config().engineIdleRpm);

    const float speedBeforeBraking=vehicle.state().speedKph;
    vehicle.setInput({0.0f,1.0f,0.0f,0.0f});
    for(int i=0;i<120;++i) vehicle.step(1.0f/60.0f,flatGround);
    assert(vehicle.state().speedKph<speedBeforeBraking);
    assert(vehicle.state().speedKph<speedBeforeBraking*0.75f);

    vehicle.setInput({0.0f,0.0f,0.8f,0.0f});
    for(int i=0;i<60;++i) vehicle.step(1.0f/60.0f,flatGround);
    assert(std::isfinite(vehicle.state().orientation.w));
    assert(vehicle.state().wheels[0].steeringAngle!=0.0f);

    VehicleConfig awd;
    awd.allWheelDrive=true;
    awd.rearWheelDrive=false;
    VehiclePhysics fourWheelDrive(awd);
    fourWheelDrive.setInput({0.7f,0.0f,0.0f,0.0f});
    for(int i=0;i<120;++i) fourWheelDrive.step(1.0f/60.0f,flatGround);
    assert(fourWheelDrive.state().speedKph>0.0f);
    std::cout<<"Vehicle physics tests passed\n";
}
