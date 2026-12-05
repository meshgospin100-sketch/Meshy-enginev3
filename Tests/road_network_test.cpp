#include "Engine/World/RoadNetwork.h"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace meshy;
int main() {
    RoadNetwork network;
    RoadSettings settings;
    settings.width=10; settings.laneWidth=3.3f; settings.lanesForward=2;
    settings.lanesBackward=1; settings.speedLimit=22.0f;
    RoadSpline eastWest; eastWest.controlPoints={{-30,0,0},{-15,0,0},{0,0,0}};
    const RoadId a=network.addRoad(eastWest,settings);
    assert(a!=0 && network.rebuild(a,1.5f,[](float,float){return 0.0f;}));
    const RoadSegment* road=network.road(a);
    assert(road && road->surface.valid() && road->markings.valid());
    assert(road->surface.vertices.front().normal.y>0.9f);
    assert(road->sidewalks.valid() && road->lanes.size()==3);
    assert(road->lanes[0].forward && !road->lanes[2].forward);
    assert(std::abs(road->sampledCenterline.front().y-0.04f)<0.001f);

    RoadSpline northSouth; northSouth.controlPoints={{0,0,0},{0,0,15},{0,0,30}};
    const RoadId b=network.addRoad(northSouth,settings);
    assert(b && network.rebuild(b));
    assert(network.validate());
    RoadNodeId start=network.road(a)->startNode;
    RoadNodeId center=network.road(a)->endNode;
    RoadNodeId finish=network.road(b)->endNode;
    assert(network.nodes().at(center).intersection);
    assert(network.nodes().at(center).intersectionSurface.valid());
    assert(network.nodes().at(center).intersectionSurface.indices.size()>=72);
    const auto& lanesA=network.road(a)->lanes;
    assert(std::abs(lanesA[0].centerline.front().z-lanesA[1].centerline.front().z)>1.0f);
    assert(std::abs(lanesA[1].centerline.front().z-lanesA[2].centerline.front().z)>1.0f);
    assert(network.findRoute(start,finish).size()>=3);
    assert(network.setTrafficSignal(center,true));
    network.updateSignals(19.0f);
    assert(network.nodes().at(center).signal==TrafficSignal::Yellow);

    TrafficSimulation traffic(network);
    const auto car=traffic.spawn(start,center,12.0f);
    assert(car!=0);
    for(int i=0;i<240;++i) traffic.update(1.0f/60.0f);
    assert(!traffic.vehicles().empty());
    assert(traffic.vehicles().front().position.x>-30.0f);
    assert(traffic.remove(car));

    RoadSettings bridge=settings; bridge.structure=RoadStructure::Bridge;
    RoadSpline bridgeSpline; bridgeSpline.controlPoints={{0,8,0},{10,8,0},{20,8,0}};
    const auto bridgeId=network.addRoad(bridgeSpline,bridge);
    assert(bridgeId && network.rebuild(bridgeId));
    assert(network.road(bridgeId)->barriers.valid());
    RoadSettings tunnel=bridge; tunnel.structure=RoadStructure::Tunnel; tunnel.barriers=false;
    RoadSpline tunnelSpline; tunnelSpline.controlPoints={{0,0,20},{10,0,20},{20,0,20}};
    const auto tunnelId=network.addRoad(tunnelSpline,tunnel);
    assert(tunnelId && network.rebuild(tunnelId));
    assert(network.road(tunnelId)->tunnelLining.valid());

    const std::string saved=network.serialize();
    RoadNetwork restored;
    std::string error;
    assert(restored.deserialize(saved,&error));
    assert(restored.roads().size()==network.roads().size());
    assert(restored.validate(&error));
    assert(!restored.deserialize("not a road file",&error));
    assert(network.removeRoad(b));
    assert(network.road(b)==nullptr);
    assert(network.road(a)->lanes.size()==3);
    assert(network.validate(&error));
    std::cout<<"Road network tests passed\n";
}
