#pragma once

#include "Engine/Math/Math.h"
#include <array>
#include <cstdint>
#include <functional>

namespace meshy {

struct VehicleGroundHit {
    Vec3 point{};
    Vec3 normal{0,1,0};
    float distance = 0.0f;
    float friction = 1.0f;
};

using VehicleGroundQuery = std::function<bool(Vec3 origin, Vec3 direction,
                                               float maxDistance, VehicleGroundHit& hit)>;

struct VehicleInput {
    float throttle = 0.0f;   // [-1, 1], negative requests reverse
    float brake = 0.0f;      // [0, 1]
    float steering = 0.0f;   // [-1, 1]
    float handbrake = 0.0f;  // [0, 1]
};

struct TorquePoint {
    float rpm = 1000.0f;
    float torqueNm = 250.0f;
};

struct VehicleConfig {
    float mass = 1400.0f;
    Vec3 inertia{650.0f, 1800.0f, 2100.0f};
    float wheelbase = 2.65f;
    float trackWidth = 1.58f;
    float wheelRadius = 0.34f;
    float suspensionRestLength = 0.32f;
    float suspensionTravel = 0.18f;
    float springRate = 32000.0f;
    float compressionDamping = 4200.0f;
    float reboundDamping = 5200.0f;
    float antiRollFront = 6500.0f;
    float antiRollRear = 4800.0f;
    float steeringLockDegrees = 34.0f;
    float steeringSpeed = 5.0f;
    float engineIdleRpm = 850.0f;
    float engineRedlineRpm = 6500.0f;
    float finalDrive = 3.42f;
    float reverseRatio = 3.1f;
    std::array<float,6> forwardRatios{{3.2f,2.1f,1.52f,1.18f,0.92f,0.74f}};
    std::uint8_t forwardGearCount = 6;
    float shiftUpRpm = 5900.0f;
    float shiftDownRpm = 1800.0f;
    float drivetrainEfficiency = 0.88f;
    float differentialLock = 0.25f;
    float brakeTorque = 4200.0f;
    float handbrakeTorque = 6500.0f;
    float tireGrip = 1.15f;
    float longitudinalStiffness = 9.0f;
    float lateralStiffness = 7.5f;
    float rollingResistance = 0.015f;
    float dragCoefficientArea = 0.68f;
    float airDensity = 1.225f;
    float centerOfMassHeight = 0.48f;
    float maxSteeringRate = 4.5f;
    bool allWheelDrive = false;
    bool rearWheelDrive = true;
    bool automaticTransmission = true;
    bool absEnabled = true;
    bool tractionControlEnabled = true;
    std::array<TorquePoint,7> torqueCurve{{
        {800,180},{1500,245},{2500,310},{3500,350},
        {4500,365},{5500,350},{6500,300}
    }};
};

struct VehicleWheelState {
    Vec3 connectionLocal{};
    Vec3 contactPoint{};
    Vec3 contactNormal{0,1,0};
    float suspensionLength = 0.32f;
    float compression = 0.0f;
    float normalLoad = 0.0f;
    float angularSpeed = 0.0f;
    float rotationRadians = 0.0f;
    float steeringAngle = 0.0f;
    float longitudinalSlip = 0.0f;
    float lateralSlip = 0.0f;
    float tireForceLongitudinal = 0.0f;
    float tireForceLateral = 0.0f;
    bool inContact = false;
};

struct VehicleState {
    Vec3 position{0.0f,0.85f,0.0f};
    Quat orientation{};
    Vec3 linearVelocity{};
    Vec3 angularVelocity{};
    float engineRpm = 850.0f;
    float engineLoad = 0.0f;
    float steeringAngle = 0.0f;
    float speedMetersPerSecond = 0.0f;
    float speedKph = 0.0f;
    float gear = 1.0f;
    std::uint8_t currentGear = 1;
    bool reverse = false;
    bool engineRunning = true;
    std::array<VehicleWheelState,4> wheels{};
};

class VehiclePhysics {
public:
    VehiclePhysics();
    explicit VehiclePhysics(const VehicleConfig& config);

    void configure(const VehicleConfig& config);
    const VehicleConfig& config() const { return config_; }
    VehicleState& state() { return state_; }
    const VehicleState& state() const { return state_; }
    const VehicleInput& input() const { return input_; }
    void setInput(const VehicleInput& input);
    void reset(Vec3 position, Quat orientation = {});
    void setGear(std::uint8_t gear);
    void step(float deltaSeconds, const VehicleGroundQuery& groundQuery);

private:
    float engineTorque(float rpm) const;
    float currentGearRatio() const;
    void updateTransmission(float deltaSeconds, float wheelRpm);
    VehicleConfig config_{};
    VehicleState state_{};
    VehicleInput input_{};
    float shiftCooldown_ = 0.0f;
};

} // namespace meshy
