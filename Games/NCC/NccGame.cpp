#include "Games/NCC/NccGame.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <unordered_set>\n#include <utility>

namespace meshy::ncc {
namespace {
float distanceSquaredXZ(Vec3 a, Vec3 b) {
    const float x = a.x - b.x;
    const float z = a.z - b.z;
    return x*x + z*z;
}

bool finiteVec(Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

std::uint8_t heatStars(float heat) {
    if (heat >= 92.0f) return 5;
    if (heat >= 75.0f) return 4;
    if (heat >= 55.0f) return 3;
    if (heat >= 32.0f) return 2;
    if (heat >= 12.0f) return 1;
    return 0;
}
}

District districtAt(Vec3 p) {
    if (!finiteVec(p)) return District::Unknown;
    if (p.x >= -42.0f && p.x <= 42.0f && p.z >= -42.0f && p.z <= 42.0f)
        return District::Central;
    if (p.x >= -155.0f && p.x < -42.0f && p.z >= -65.0f && p.z <= 82.0f)
        return District::WestHeights;
    if (p.x > 42.0f && p.x <= 150.0f && p.z >= -65.0f && p.z < 72.0f)
        return District::EastMarket;
    if (p.x >= -42.0f && p.x <= 135.0f && p.z > 72.0f && p.z <= 178.0f)
        return District::IndustrialQuarter;
    if (p.x >= -105.0f && p.x <= 95.0f && p.z < -42.0f && p.z >= -178.0f)
        return District::SouthEstate;
    if (p.x > 150.0f && p.x <= 310.0f && p.z >= -25.0f && p.z <= 190.0f)
        return District::AirportCorridor;
    return District::Unknown;
}

NccGame::NccGame() {
    districts_ = {
        {District::Central, "Central District", {0,0,0}, {42,0,42}},
        {District::WestHeights, "West Heights", {-98,0,8}, {57,0,73}},
        {District::EastMarket, "East Market", {96,0,3}, {54,0,68}},
        {District::IndustrialQuarter, "Industrial Quarter", {46,0,125}, {89,0,53}},
        {District::SouthEstate, "South Estate", {-5,0,-110}, {100,0,68}},
        {District::AirportCorridor, "Airport Corridor", {230,0,82}, {80,0,107}}
    };

    MissionDefinition first;
    first.id = "NCC-M01";
    first.title = "A New Face";
    first.briefing = "Meet your first contact in East Market and learn how the city jobs work.";
    first.district = District::EastMarket;
    first.objectives = {
        {ObjectiveType::ReachLocation, "Reach East Market", {}, {78,0,20}, 10.0f, 0.0f},
        {ObjectiveType::Interact, "Meet the local contact", "east_market_contact", {86,0,20}, 5.0f, 0.0f}
    };
    first.cashReward = 1200;
    first.reputationReward = 75;
    missions_.push_back(first);

    MissionDefinition second;
    second.id = "NCC-M02";
    second.title = "Warehouse Transit";
    second.briefing = "Collect the dispatch record, then take it to the marked industrial drop point.";
    second.district = District::IndustrialQuarter;
    second.requiredReputation = 50;
    second.objectives = {
        {ObjectiveType::Interact, "Collect the dispatch record", "industrial_dispatch", {55,0,112}, 6.0f, 0.0f},
        {ObjectiveType::ReachLocation, "Reach the industrial drop point", {}, {112,0,145}, 9.0f, 0.0f}
    };
    second.cashReward = 2400;
    second.reputationReward = 110;
    missions_.push_back(second);

    MissionDefinition third;
    third.id = "NCC-M03";
    third.title = "Central Circuit";
    third.briefing = "Complete the three city checkpoints before the time limit expires.";
    third.district = District::Central;
    third.requiredReputation = 150;
    third.timeLimitSeconds = 210.0f;
    third.objectives = {
        {ObjectiveType::ReachLocation, "Checkpoint 1", {}, {12,0,-12}, 8.0f, 0.0f},
        {ObjectiveType::ReachLocation, "Checkpoint 2", {}, {-18,0,24}, 8.0f, 0.0f},
        {ObjectiveType::ReachLocation, "Checkpoint 3", {}, {25,0,18}, 8.0f, 0.0f}
    };
    third.cashReward = 3600;
    third.reputationReward = 190;
    missions_.push_back(third);

    startNewGame();
}

void NccGame::startNewGame(Vec3 spawnPosition) {
    profile_ = {2500, 0, 0};
    playerPosition_ = finiteVec(spawnPosition) ? spawnPosition : Vec3{};
    wantedHeat_ = 0.0f;
    missionElapsedSeconds_ = 0.0f;
    objectiveElapsedSeconds_ = 0.0f;
    currentMissionId_.clear();
    objectiveIndex_ = 0;
    missionStatus_ = MissionStatus::None;
    completedMissionIds_.clear();
}

void NccGame::setPlayerPosition(Vec3 position) {
    if (finiteVec(position)) playerPosition_ = position;
}

District NccGame::currentDistrict() const {
    return districtAt(playerPosition_);
}

const MissionDefinition* NccGame::findMission(const std::string& id) const {
    const auto it = std::find_if(missions_.begin(), missions_.end(),
        [&id](const MissionDefinition& mission) { return mission.id == id; });
    return it == missions_.end() ? nullptr : &*it;
}

const MissionDefinition* NccGame::currentMission() const {
    return currentMissionId_.empty() ? nullptr : findMission(currentMissionId_);
}

void NccGame::setError(std::string* error, const std::string& message) const {
    if (error) *error = message;
}

bool NccGame::acceptMission(const std::string& missionId, std::string* error) {
    if (missionStatus_ == MissionStatus::Active) {
        setError(error, "Finish or abandon the active mission first");
        return false;
    }
    const MissionDefinition* mission = findMission(missionId);
    if (!mission) {
        setError(error, "Unknown NCC mission");
        return false;
    }
    if (std::find(completedMissionIds_.begin(), completedMissionIds_.end(), missionId)
            != completedMissionIds_.end()) {
        setError(error, "This mission has already been completed");
        return false;
    }
    if (profile_.reputation < mission->requiredReputation) {
        setError(error, "Not enough reputation to unlock this mission");
        return false;
    }
    currentMissionId_ = missionId;
    objectiveIndex_ = 0;
    missionElapsedSeconds_ = 0.0f;
    objectiveElapsedSeconds_ = 0.0f;
    missionStatus_ = MissionStatus::Active;
    if (error) error->clear();
    return true;
}

bool NccGame::near(Vec3 point, float radius) const {
    return finiteVec(point) && std::isfinite(radius) && radius > 0.0f &&
           distanceSquaredXZ(playerPosition_, point) <= radius*radius;
}

void NccGame::advanceObjective() {
    const MissionDefinition* mission = currentMission();
    if (!mission || missionStatus_ != MissionStatus::Active) return;
    ++objectiveIndex_;
    objectiveElapsedSeconds_ = 0.0f;
    if (objectiveIndex_ >= mission->objectives.size()) completeMission();
}

void NccGame::completeMission() {
    const MissionDefinition* mission = currentMission();
    if (!mission || missionStatus_ != MissionStatus::Active) return;
    profile_.cash += mission->cashReward;
    profile_.reputation += mission->reputationReward;
    ++profile_.completedMissions;
    if (std::find(completedMissionIds_.begin(), completedMissionIds_.end(), mission->id)
            == completedMissionIds_.end()) completedMissionIds_.push_back(mission->id);
    missionStatus_ = MissionStatus::Completed;
}

void NccGame::failMission() {
    if (missionStatus_ == MissionStatus::Active) missionStatus_ = MissionStatus::Failed;
}

bool NccGame::interact(const std::string& targetId) {
    if (missionStatus_ != MissionStatus::Active) return false;
    const MissionDefinition* mission = currentMission();
    if (!mission || objectiveIndex_ >= mission->objectives.size()) return false;
    const MissionObjective& objective = mission->objectives[objectiveIndex_];
    if (objective.type != ObjectiveType::Interact || objective.targetId != targetId ||
        !near(objective.location, objective.radius)) return false;
    advanceObjective();
    return true;
}

bool NccGame::abandonMission() {
    if (missionStatus_ != MissionStatus::Active) return false;
    failMission();
    return true;
}

void NccGame::reportIncident(Incident incident, float severity) {
    if (!std::isfinite(severity)) return;
    const float intensity = std::clamp(severity, 0.0f, 1.0f);
    float baseHeat = 0.0f;
    switch (incident) {
        case Incident::PublicDisturbance: baseHeat = 9.0f; break;
        case Incident::PropertyDamage: baseHeat = 14.0f; break;
        case Incident::UnauthorizedVehicleUse: baseHeat = 22.0f; break;
        case Incident::VehicleCollision: baseHeat = 7.0f; break;
    }
    wantedHeat_ = std::clamp(wantedHeat_ + baseHeat * intensity, 0.0f, 100.0f);
}

void NccGame::update(float deltaSeconds) {
    if (!std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f) return;
    const float dt = std::min(deltaSeconds, 60.0f);
    if (wantedHeat_ > 0.0f) {
        const float decay = wantedStars() > 0 ? 0.9f : 1.8f;
        wantedHeat_ = std::max(0.0f, wantedHeat_ - decay * dt);
    }
    if (missionStatus_ != MissionStatus::Active) return;
    const MissionDefinition* mission = currentMission();
    if (!mission || objectiveIndex_ >= mission->objectives.size()) {
        failMission();
        return;
    }
    missionElapsedSeconds_ += dt;
    if (mission->timeLimitSeconds > 0.0f &&
        missionElapsedSeconds_ > mission->timeLimitSeconds) {
        failMission();
        return;
    }
    const MissionObjective& objective = mission->objectives[objectiveIndex_];
    if (objective.type == ObjectiveType::ReachLocation &&
        near(objective.location, objective.radius)) {
        advanceObjective();
    } else if (objective.type == ObjectiveType::Wait) {
        if (near(objective.location, objective.radius)) objectiveElapsedSeconds_ += dt;
        else objectiveElapsedSeconds_ = 0.0f;
        if (objectiveElapsedSeconds_ >= objective.durationSeconds) advanceObjective();
    }
}

std::uint8_t NccGame::wantedStars() const {
    return heatStars(wantedHeat_);
}

LawResponse NccGame::lawResponse() const {
    switch (wantedStars()) {
        case 0: return LawResponse::Calm;
        case 1:
        case 2: return LawResponse::PatrolAlert;
        case 3:
        case 4: return LawResponse::ActivePursuit;
        default: return LawResponse::CitywideAlert;
    }
}

bool NccGame::save(const std::string& path) const {
    std::ofstream out(path, std::ios::trunc);
    if (!out) return false;
    out << "NCC_SAVE 1\n"
        << profile_.cash << ' ' << profile_.reputation << ' '
        << profile_.completedMissions << '\n'
        << std::setprecision(9) << playerPosition_.x << ' ' << playerPosition_.y << ' '
        << playerPosition_.z << '\n' << wantedHeat_ << '\n'
        << static_cast<unsigned>(missionStatus_) << ' '
        << std::quoted(currentMissionId_) << ' ' << objectiveIndex_ << ' '
        << missionElapsedSeconds_ << ' ' << objectiveElapsedSeconds_ << '\n'
        << completedMissionIds_.size() << '\n';
    for (const auto& id : completedMissionIds_) out << std::quoted(id) << '\n';
    return static_cast<bool>(out);
}

bool NccGame::load(const std::string& path, std::string* error) {
    std::ifstream in(path);
    if (!in) {
        setError(error, "Could not open NCC save file");
        return false;
    }
    std::string magic;
    unsigned version = 0, rawStatus = 0;
    PlayerProfile profile;
    Vec3 position;
    float heat = 0.0f, missionTime = 0.0f, objectiveTime = 0.0f;
    std::string missionId;
    std::size_t objective = 0, completedCount = 0;
    if (!(in >> magic >> version) || magic != "NCC_SAVE" || version != 1 ||
        !(in >> profile.cash >> profile.reputation >> profile.completedMissions
             >> position.x >> position.y >> position.z >> heat
             >> rawStatus >> std::quoted(missionId) >> objective
             >> missionTime >> objectiveTime >> completedCount)) {
        setError(error, "Invalid or unsupported NCC save data");
        return false;
    }
    if (profile.cash < 0 || profile.reputation < 0 || !finiteVec(position) ||
        !std::isfinite(heat) || heat < 0.0f || heat > 100.0f ||
        rawStatus > static_cast<unsigned>(MissionStatus::Failed) ||
        !std::isfinite(missionTime) || missionTime < 0.0f ||
        !std::isfinite(objectiveTime) || objectiveTime < 0.0f ||
        completedCount > missions_.size()) {
        setError(error, "NCC save data contains invalid player or mission values");
        return false;
    }
    std::vector<std::string> completed;
    std::unordered_set<std::string> unique;
    for (std::size_t i=0; i<completedCount; ++i) {
        std::string id;
        if (!(in >> std::quoted(id)) || !findMission(id) || !unique.insert(id).second) {
            setError(error, "NCC save data contains an unknown or duplicate completed mission");
            return false;
        }
        completed.push_back(std::move(id));
    }
    in >> std::ws;
    if (!in.eof()) {
        setError(error, "NCC save data has unexpected trailing content");
        return false;
    }
    const auto status = static_cast<MissionStatus>(rawStatus);
    const MissionDefinition* mission = missionId.empty() ? nullptr : findMission(missionId);
    if ((status == MissionStatus::None && (!missionId.empty() || objective != 0)) ||
        (status != MissionStatus::None && !mission) ||
        (status == MissionStatus::Active &&
            (!mission || objective >= mission->objectives.size())) ||
        (status != MissionStatus::Active && objective > (mission ? mission->objectives.size() : 0U)) ||
        (mission && objectiveTime > mission->timeLimitSeconds + 1.0f &&
            mission->timeLimitSeconds > 0.0f)) {
        setError(error, "NCC save data contains an inconsistent mission state");
        return false;
    }
    profile_ = profile;
    playerPosition_ = position;
    wantedHeat_ = heat;
    missionStatus_ = status;
    currentMissionId_ = std::move(missionId);
    objectiveIndex_ = objective;
    missionElapsedSeconds_ = missionTime;
    objectiveElapsedSeconds_ = objectiveTime;
    completedMissionIds_ = std::move(completed);
    if (error) error->clear();
    return true;
}

} // namespace meshy::ncc
