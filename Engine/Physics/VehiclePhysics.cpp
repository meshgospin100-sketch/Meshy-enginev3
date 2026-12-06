#include "Engine/Physics/VehiclePhysics.h"

#include <algorithm>
#include <cmath>

namespace meshy {
namespace {
constexpr float kEpsilon = 1.0e-5f;
constexpr float kHalfPi = 1.57079632679489661923f;

Quat conjugate(Quat q) { return {-q.x,-q.y,-q.z,q.w}; }
Vec3 rotate(Quat q, Vec3 v) {
    const Quat p{v.x,v.y,v.z,0.0f};
    const Quat r=q*p*conjugate(q);
    return {r.x,r.y,r.z};
}
Vec3 inverseRotate(Quat q, Vec3 v) { return rotate(conjugate(q),v); }
float clamp01(float v) { return std::clamp(v,0.0f,1.0f); }
float moveToward(float current,float target,float amount) {
    if(current<target) return std::min(current+amount,target);
    return std::max(current-amount,target);
}
float sign(float v) { return (v>0.0f)-(v<0.0f); }
void integrateOrientation(Quat& q,Vec3 angularVelocity,float dt) {
    const Quat omega{angularVelocity.x,angularVelocity.y,angularVelocity.z,0.0f};
    const Quat derivative=omega*q;
    q=normalized({q.x+0.5f*derivative.x*dt,q.y+0.5f*derivative.y*dt,
                  q.z+0.5f*derivative.z*dt,q.w+0.5f*derivative.w*dt});
}
float curveTorque(const VehicleConfig& c,float rpm) {
    if(rpm<=c.torqueCurve.front().rpm) return c.torqueCurve.front().torqueNm;
    for(std::size_t i=1;i<c.torqueCurve.size();++i) {
        if(rpm<=c.torqueCurve[i].rpm) {
            const auto& a=c.torqueCurve[i-1]; const auto& b=c.torqueCurve[i];
            const float t=(rpm-a.rpm)/std::max(b.rpm-a.rpm,kEpsilon);
            return a.torqueNm+(b.torqueNm-a.torqueNm)*t;
        }
    }
    return c.torqueCurve.back().torqueNm;
}
}

VehiclePhysics::VehiclePhysics() { configure(VehicleConfig{}); }
VehiclePhysics::VehiclePhysics(const VehicleConfig& config) { configure(config); }

void VehiclePhysics::configure(const VehicleConfig& config) {
    config_=config;
    config_.mass=std::max(config_.mass,1.0f);
    config_.wheelRadius=std::max(config_.wheelRadius,0.05f);
    config_.suspensionRestLength=std::max(config_.suspensionRestLength,0.05f);
    config_.forwardGearCount=std::clamp<std::uint8_t>(config_.forwardGearCount,1,6);
    config_.drivetrainEfficiency=clamp01(config_.drivetrainEfficiency);
    config_.tireGrip=std::max(config_.tireGrip,0.05f);
    const float frontZ=config_.wheelbase*0.5f;
    const float rearZ=-frontZ;
    const float halfTrack=config_.trackWidth*0.5f;
    const float mountY=-std::max(config_.centerOfMassHeight*0.35f,0.12f);
    const std::array<Vec3,4> mounts{{
        {-halfTrack,mountY,frontZ},{halfTrack,mountY,frontZ},
        {-halfTrack,mountY,rearZ},{halfTrack,mountY,rearZ}
    }};
    for(std::size_t i=0;i<4;++i) state_.wheels[i].connectionLocal=mounts[i];
    state_.engineRpm=std::max(config_.engineIdleRpm,1.0f);
}

void VehiclePhysics::setInput(const VehicleInput& input) {
    input_.throttle=std::clamp(input.throttle,-1.0f,1.0f);
    input_.brake=clamp01(input.brake);
    input_.steering=std::clamp(input.steering,-1.0f,1.0f);
    input_.handbrake=clamp01(input.handbrake);
}

void VehiclePhysics::reset(Vec3 position,Quat orientation) {
    state_=VehicleState{};
    state_.position=position;
    state_.orientation=normalized(orientation);
    state_.engineRpm=config_.engineIdleRpm;
    state_.currentGear=1;
    state_.gear=1.0f;
    const float frontZ=config_.wheelbase*0.5f;
    const float halfTrack=config_.trackWidth*0.5f;
    const float mountY=-std::max(config_.centerOfMassHeight*0.35f,0.12f);
    const std::array<Vec3,4> mounts{{
        {-halfTrack,mountY,frontZ},{halfTrack,mountY,frontZ},
        {-halfTrack,mountY,-frontZ},{halfTrack,mountY,-frontZ}
    }};
    for(std::size_t i=0;i<4;++i) state_.wheels[i].connectionLocal=mounts[i];
    shiftCooldown_=0.0f;
}

void VehiclePhysics::setGear(std::uint8_t gear) {
    state_.currentGear=std::clamp<std::uint8_t>(gear,1,config_.forwardGearCount);
    state_.reverse=false;
    shiftCooldown_=0.35f;
}

float VehiclePhysics::engineTorque(float rpm) const {
    return std::max(0.0f,curveTorque(config_,rpm));
}

float VehiclePhysics::currentGearRatio() const {
    if(state_.reverse) return -config_.reverseRatio;
    const std::size_t index=std::clamp<std::size_t>(state_.currentGear-1,0,config_.forwardGearCount-1);
    return config_.forwardRatios[index];
}

void VehiclePhysics::updateTransmission(float deltaSeconds,float wheelRpm) {
    shiftCooldown_=std::max(0.0f,shiftCooldown_-deltaSeconds);
    if(!config_.automaticTransmission||shiftCooldown_>0.0f) return;
    if(input_.throttle< -0.1f && state_.speedKph<2.0f) {
        state_.reverse=true;
        return;
    }
    if(input_.throttle>0.1f) state_.reverse=false;
    if(state_.reverse) return;
    if(state_.engineRpm>config_.shiftUpRpm && state_.currentGear<config_.forwardGearCount) {
        ++state_.currentGear; shiftCooldown_=0.45f;
    } else if(state_.engineRpm<config_.shiftDownRpm && state_.currentGear>1) {
        --state_.currentGear; shiftCooldown_=0.45f;
    }
    (void)wheelRpm;
}

void VehiclePhysics::step(float deltaSeconds,const VehicleGroundQuery& groundQuery) {
    if(!std::isfinite(deltaSeconds)||deltaSeconds<=0.0f||!groundQuery) return;
    const float dt=std::min(deltaSeconds,1.0f/30.0f);
    const Quat orientation=normalized(state_.orientation);
    const Vec3 up=normalized(rotate(orientation,{0,1,0}));
    const Vec3 forward=normalized(rotate(orientation,{0,0,1}));
    const Vec3 right=normalized(rotate(orientation,{1,0,0}));
    const Vec3 gravity{0.0f,-9.81f,0.0f};
    const Vec3 localVelocity=inverseRotate(orientation,state_.linearVelocity);
    state_.speedMetersPerSecond=length(state_.linearVelocity);
    state_.speedKph=state_.speedMetersPerSecond*3.6f;
    const float targetSteering=input_.steering*radians(config_.steeringLockDegrees);
    state_.steeringAngle=moveToward(state_.steeringAngle,targetSteering,config_.maxSteeringRate*dt);

    const float averageWheelRpm=(std::abs(state_.wheels[0].angularSpeed)+
        std::abs(state_.wheels[1].angularSpeed)+std::abs(state_.wheels[2].angularSpeed)+
        std::abs(state_.wheels[3].angularSpeed))*60.0f/(4.0f*2.0f*kPi);
    updateTransmission(dt,averageWheelRpm);
    const float ratio=currentGearRatio()*config_.finalDrive;
    const float drivenWheelRpm=std::max(averageWheelRpm,config_.engineIdleRpm*0.25f);
    const float freeEngineRpm=config_.engineIdleRpm+
        std::abs(input_.throttle)*(config_.engineRedlineRpm-config_.engineIdleRpm);
    const float coupledRpm=drivenWheelRpm*std::abs(ratio);
    state_.engineRpm=std::clamp(std::max(config_.engineIdleRpm,
        coupledRpm+(freeEngineRpm-coupledRpm)*0.18f),
        config_.engineIdleRpm,config_.engineRedlineRpm);
    if(input_.throttle==0.0f && state_.speedMetersPerSecond<0.5f)
        state_.engineRpm=moveToward(state_.engineRpm,config_.engineIdleRpm,1800.0f*dt);
    const float engineForce=engineTorque(state_.engineRpm)*std::abs(ratio)*
        config_.drivetrainEfficiency/config_.wheelRadius*input_.throttle;
    state_.engineLoad=std::abs(input_.throttle);

    std::array<float,4> driveForce{};
    std::array<float,4> brakeTorque{};
    const bool frontDrive=config_.allWheelDrive||!config_.rearWheelDrive;
    const bool rearDrive=config_.allWheelDrive||config_.rearWheelDrive;
    const float drivenCount=static_cast<float>((frontDrive?2:0)+(rearDrive?2:0));
    for(std::size_t i=0;i<4;++i) {
        const bool driven=i<2?frontDrive:rearDrive;
        if(driven&&drivenCount>0.0f) driveForce[i]=engineForce/drivenCount;
        brakeTorque[i]=input_.brake*config_.brakeTorque+
            ((i>=2)?input_.handbrake*config_.handbrakeTorque:0.0f);
    }

    std::array<float,4> compression{};
    std::array<float,4> suspensionForce{};
    std::array<Vec3,4> wheelWorld{};
    std::array<Vec3,4> hitPoints{};
    std::array<Vec3,4> hitNormals{};
    std::array<float,4> groundFriction{{1.0f,1.0f,1.0f,1.0f}};
    std::array<bool,4> contact{};
    const float rayLength=config_.suspensionRestLength+config_.wheelRadius+config_.suspensionTravel;
    for(std::size_t i=0;i<4;++i) {
        auto& wheel=state_.wheels[i];
        wheelWorld[i]=state_.position+rotate(orientation,wheel.connectionLocal);
        VehicleGroundHit hit{};
        if(groundQuery(wheelWorld[i],-up,rayLength,hit)&&
           hit.distance>=0.0f&&hit.distance<=rayLength&&lengthSquared(hit.normal)>0.5f) {
            contact[i]=true;
            hitPoints[i]=hit.point;
            hitNormals[i]=normalized(hit.normal);
            groundFriction[i]=std::isfinite(hit.friction)?std::max(0.05f,hit.friction):1.0f;
            const float rawLength=hit.distance-config_.wheelRadius;
            wheel.suspensionLength=std::clamp(rawLength,
                config_.suspensionRestLength-config_.suspensionTravel,
                config_.suspensionRestLength+config_.suspensionTravel);
            compression[i]=std::max(0.0f,config_.suspensionRestLength-wheel.suspensionLength);
            const Vec3 pointVelocity=state_.linearVelocity+
                cross(state_.angularVelocity,hit.point-state_.position);
            const float suspensionVelocity=dot(pointVelocity,-up);
            const float damping=suspensionVelocity<0.0f?
                config_.compressionDamping:config_.reboundDamping;
            suspensionForce[i]=std::max(0.0f,config_.springRate*compression[i]+
                damping*suspensionVelocity);
            wheel.inContact=true;
            wheel.contactPoint=hit.point;
            wheel.contactNormal=hitNormals[i];
            wheel.compression=compression[i];
        } else {
            wheel.inContact=false;
            wheel.compression=0.0f;
            wheel.suspensionLength=config_.suspensionRestLength;
            wheel.normalLoad=0.0f;
        }
    }
    const float antiRollFront=(compression[0]-compression[1])*config_.antiRollFront;
    const float antiRollRear=(compression[2]-compression[3])*config_.antiRollRear;
    suspensionForce[0]=std::max(0.0f,suspensionForce[0]-antiRollFront);
    suspensionForce[1]=std::max(0.0f,suspensionForce[1]+antiRollFront);
    suspensionForce[2]=std::max(0.0f,suspensionForce[2]-antiRollRear);
    suspensionForce[3]=std::max(0.0f,suspensionForce[3]+antiRollRear);

    Vec3 totalForce=gravity*config_.mass;
    Vec3 totalTorque{};
    const float speed=length(state_.linearVelocity);
    totalForce+=-state_.linearVelocity*(0.5f*config_.airDensity*
        config_.dragCoefficientArea*speed);
    totalForce+=-state_.linearVelocity*(config_.rollingResistance*config_.mass*9.81f);
    float wheelRpmSum=0.0f;
    for(std::size_t i=0;i<4;++i) {
        auto& wheel=state_.wheels[i];
        if(!contact[i]) {
            wheel.angularSpeed*=std::max(0.0f,1.0f-0.12f*dt);
            wheel.rotationRadians+=wheel.angularSpeed*dt;
            continue;
        }
        const Vec3 arm=hitPoints[i]-state_.position;
        const Vec3 pointVelocity=state_.linearVelocity+cross(state_.angularVelocity,arm);
        const Vec3 normal=hitNormals[i];
        const float normalLoad=suspensionForce[i];
        wheel.normalLoad=normalLoad;
        const Vec3 suspension=normal*normalLoad;
        totalForce+=suspension;
        totalTorque+=cross(arm,suspension);

        float steer=0.0f;
        if(i<2) {
            const float turnRadius=std::abs(state_.steeringAngle)>0.001f?
                config_.wheelbase/std::tan(std::abs(state_.steeringAngle)):1.0e6f;
            const float inner=std::atan(config_.wheelbase/
                std::max(turnRadius-config_.trackWidth*0.5f,0.1f));
            const float outer=std::atan(config_.wheelbase/
                (turnRadius+config_.trackWidth*0.5f));
            steer=sign(state_.steeringAngle)*(i==0?inner:outer);
        }
        wheel.steeringAngle=steer;
        const float c=std::cos(steer),s=std::sin(steer);
        Vec3 tireForward=normalized(forward*c+right*s);
        Vec3 tireRight=normalized(right*c-forward*s);
        tireForward=normalized(tireForward-normal*dot(tireForward,normal));
        tireRight=normalized(cross(normal,tireForward));
        const float longitudinalSpeed=dot(pointVelocity,tireForward);
        const float lateralSpeed=dot(pointVelocity,tireRight);
        const float wheelSurfaceSpeed=wheel.angularSpeed*config_.wheelRadius;
        const float slipRatio=(wheelSurfaceSpeed-longitudinalSpeed)/
            std::max(std::abs(longitudinalSpeed),2.0f);
        const float slipAngle=std::atan2(lateralSpeed,std::max(std::abs(longitudinalSpeed),1.0f));
        wheel.longitudinalSlip=slipRatio;
        wheel.lateralSlip=slipAngle;
        const float surfaceFriction=std::max(0.05f,config_.tireGrip*groundFriction[i]);
        float longForce=std::clamp(slipRatio*config_.longitudinalStiffness*normalLoad,
            -surfaceFriction*normalLoad,surfaceFriction*normalLoad);
        float latForce=std::clamp(-slipAngle*config_.lateralStiffness*normalLoad,
            -surfaceFriction*normalLoad,surfaceFriction*normalLoad);
        if(i>=2) {
            const float handbrakeGrip=1.0f-0.82f*input_.handbrake;
            latForce*=handbrakeGrip;
        }
        if(config_.tractionControlEnabled&&input_.throttle>0.0f&&
           std::abs(slipRatio)>0.22f) longForce*=0.65f;
        if(config_.absEnabled&&input_.brake>0.0f&&slipRatio< -0.28f) longForce*=0.7f;
        const float frictionLimit=surfaceFriction*normalLoad;
        const float combined=std::sqrt(longForce*longForce+latForce*latForce);
        if(combined>frictionLimit&&combined>kEpsilon) {
            const float scale=frictionLimit/combined;
            longForce*=scale; latForce*=scale;
        }
        wheel.tireForceLongitudinal=longForce;
        wheel.tireForceLateral=latForce;
        const Vec3 tireForce=tireForward*longForce+tireRight*latForce;
        totalForce+=tireForce;
        totalTorque+=cross(arm,tireForce);

        const float driveTorque=driveForce[i]*config_.wheelRadius;
        const float tireReaction=longForce*config_.wheelRadius;
        const float brakeSign=std::abs(wheel.angularSpeed)>0.2f?
            sign(wheel.angularSpeed):sign(longitudinalSpeed);
        float netWheelTorque=driveTorque-tireReaction-
            brakeSign*brakeTorque[i];
        if(std::abs(wheel.angularSpeed)<0.2f&&
           std::abs(driveTorque)<brakeTorque[i]) netWheelTorque=0.0f;
        const float wheelInertia=std::max(0.5f,0.5f*18.0f*
            config_.wheelRadius*config_.wheelRadius);
        wheel.angularSpeed+=netWheelTorque/wheelInertia*dt;
        wheel.rotationRadians+=wheel.angularSpeed*dt;
        wheelRpmSum+=std::abs(wheel.angularSpeed)*60.0f/(2.0f*kPi);
    }

    state_.linearVelocity+=totalForce/config_.mass*dt;
    state_.position+=state_.linearVelocity*dt;
    const Vec3 localTorque=inverseRotate(orientation,totalTorque);
    const Vec3 localAngular=inverseRotate(orientation,state_.angularVelocity);
    const Vec3 inertia{
        std::max(config_.inertia.x,1.0f),std::max(config_.inertia.y,1.0f),
        std::max(config_.inertia.z,1.0f)};
    const Vec3 angularAcceleration{
        (localTorque.x-(inertia.z-inertia.y)*localAngular.y*localAngular.z)/inertia.x,
        (localTorque.y-(inertia.x-inertia.z)*localAngular.z*localAngular.x)/inertia.y,
        (localTorque.z-(inertia.y-inertia.x)*localAngular.x*localAngular.y)/inertia.z
    };
    Vec3 updatedLocalAngular=localAngular+angularAcceleration*dt;
    updatedLocalAngular*=std::max(0.0f,1.0f-0.08f*dt);
    state_.angularVelocity=rotate(orientation,updatedLocalAngular);
    integrateOrientation(state_.orientation,state_.angularVelocity,dt);
    state_.speedMetersPerSecond=length(state_.linearVelocity);
    state_.speedKph=state_.speedMetersPerSecond*3.6f;
    if(wheelRpmSum>0.0f&&input_.throttle==0.0f)
        state_.engineRpm=std::max(config_.engineIdleRpm,
            std::min(state_.engineRpm,wheelRpmSum*0.25f*std::abs(ratio)));
}

} // namespace meshy
