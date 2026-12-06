#include "Games/NCC/NccGame.h"

#include <cassert>
#include <cmath>
#include <cstdio>

int main() {
    using namespace meshy;
    using namespace meshy::ncc;

    NccGame game;
    game.startNewGame({0,0,0});
    assert(game.currentDistrict() == District::Central);
    assert(game.profile().cash == 2500);
    assert(game.missions().size() == 3);

    std::string error;
    assert(!game.acceptMission("missing", &error));
    assert(!error.empty());
    assert(game.acceptMission("NCC-M01", &error));
    assert(game.missionStatus() == MissionStatus::Active);

    game.setPlayerPosition({78,0,20});
    game.update(1.0f);
    assert(game.objectiveIndex() == 1);
    assert(!game.interact("wrong_target"));
    game.setPlayerPosition({86,0,20});
    assert(game.interact("east_market_contact"));
    assert(game.missionStatus() == MissionStatus::Completed);
    assert(game.profile().cash == 3700);
    assert(game.profile().reputation == 75);
    assert(game.profile().completedMissions == 1);

    assert(game.acceptMission("NCC-M02", &error));
    game.setPlayerPosition({55,0,112});
    assert(game.interact("industrial_dispatch"));
    assert(game.objectiveIndex() == 1);

    const std::string save = "ncc_game_test.save";
    assert(game.save(save));
    NccGame loaded;
    assert(loaded.load(save, &error));
    assert(loaded.missionStatus() == MissionStatus::Active);
    assert(loaded.currentMission() != nullptr);
    assert(loaded.currentMission()->id == "NCC-M02");
    assert(loaded.objectiveIndex() == 1);
    assert(loaded.profile().cash == game.profile().cash);
    assert(loaded.completedMissionIds().size() == 1);
    std::remove(save.c_str());

    loaded.reportIncident(Incident::UnauthorizedVehicleUse, 1.0f);
    assert(loaded.wantedStars() == 1);
    assert(loaded.lawResponse() == LawResponse::PatrolAlert);
    loaded.reportIncident(Incident::PropertyDamage, 1.0f);
    assert(loaded.wantedStars() == 2);
    loaded.update(60.0f);
    assert(loaded.wantedHeat() == 0.0f);
    assert(loaded.wantedStars() == 0);
    assert(loaded.lawResponse() == LawResponse::Calm);

    assert(loaded.abandonMission());
    assert(loaded.missionStatus() == MissionStatus::Failed);
    assert(!loaded.acceptMission("NCC-M03", &error));
    assert(loaded.profile().reputation == 75);

    assert(districtAt({80,0,20}) == District::EastMarket);
    assert(districtAt({50,0,120}) == District::IndustrialQuarter);
    assert(districtAt({0,0,-100}) == District::SouthEstate);
    assert(districtAt({500,0,500}) == District::Unknown);
    return 0;
}
