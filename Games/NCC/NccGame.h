#pragma once

#include "Engine/Math/Math.h"

#include <cstdint>
#include <string>
#include <vector>

namespace meshy::ncc {

enum class District : std::uint8_t {
    Unknown, Central, WestHeights, EastMarket, IndustrialQuarter,
    SouthEstate, AirportCorridor
};

enum class Incident : std::uint8_t {
    PublicDisturbance, PropertyDamage, UnauthorizedVehicleUse, VehicleCollision
};

enum class ObjectiveType : std::uint8_t { ReachLocation, Interact, Wait };
enum class MissionStatus : std::uint8_t { None, Active, Completed, Failed };
enum class LawResponse : std::uint8_t { Calm, PatrolAlert, ActivePursuit, CitywideAlert };

struct DistrictInfo {
    District id = District::Unknown;
    std::string name;
    Vec3 center{};
    Vec3 halfExtents{};
};

struct MissionObjective {
    ObjectiveType type = ObjectiveType::ReachLocation;
    std::string description;
    std::string targetId;
    Vec3 location{};
    float radius = 6.0f;
    float durationSeconds = 0.0f;
};

struct MissionDefinition {
    std::string id;
    std::string title;
    std::string briefing;
    District district = District::Unknown;
    std::vector<MissionObjective> objectives;
    std::int64_t cashReward = 0;
    std::int32_t reputationReward = 0;
    std::int32_t requiredReputation = 0;
    float timeLimitSeconds = 0.0f;
};

struct PlayerProfile {
    std::int64_t cash = 0;
    std::int32_t reputation = 0;
    std::uint32_t completedMissions = 0;
};

class NccGame {
public:
    NccGame();

    void startNewGame(Vec3 spawnPosition = {});
    void update(float deltaSeconds);
    void setPlayerPosition(Vec3 position);
    bool acceptMission(const std::string& missionId, std::string* error = nullptr);
    bool abandonMission();
    bool interact(const std::string& targetId);
    void reportIncident(Incident incident, float severity = 1.0f);

    const PlayerProfile& profile() const { return profile_; }
    Vec3 playerPosition() const { return playerPosition_; }
    District currentDistrict() const;
    const std::vector<DistrictInfo>& districts() const { return districts_; }
    const std::vector<MissionDefinition>& missions() const { return missions_; }
    const MissionDefinition* currentMission() const;
    MissionStatus missionStatus() const { return missionStatus_; }
    std::size_t objectiveIndex() const { return objectiveIndex_; }
    float missionElapsedSeconds() const { return missionElapsedSeconds_; }
    float wantedHeat() const { return wantedHeat_; }
    std::uint8_t wantedStars() const;
    LawResponse lawResponse() const;
    const std::vector<std::string>& completedMissionIds() const { return completedMissionIds_; }

    bool save(const std::string& path) const;
    bool load(const std::string& path, std::string* error = nullptr);

private:
    const MissionDefinition* findMission(const std::string& id) const;
    bool near(Vec3 point, float radius) const;
    void advanceObjective();
    void completeMission();
    void failMission();
    void setError(std::string* error, const std::string& message) const;

    std::vector<DistrictInfo> districts_;
    std::vector<MissionDefinition> missions_;
    PlayerProfile profile_{};
    Vec3 playerPosition_{};
    float wantedHeat_ = 0.0f;
    float missionElapsedSeconds_ = 0.0f;
    float objectiveElapsedSeconds_ = 0.0f;
    std::string currentMissionId_;
    std::size_t objectiveIndex_ = 0;
    MissionStatus missionStatus_ = MissionStatus::None;
    std::vector<std::string> completedMissionIds_;
};

District districtAt(Vec3 worldPosition);

} // namespace meshy::ncc
