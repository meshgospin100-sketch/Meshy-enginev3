#pragma once

#include "Engine/Math/Math.h"
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace meshy {

using RoadId = std::uint32_t;
using RoadNodeId = std::uint32_t;

enum class RoadKind { Local, Arterial, Highway, Alley, Pedestrian };
enum class RoadStructure { Ground, Bridge, Tunnel };
enum class RoadSurface { Asphalt, Concrete, Gravel, Cobblestone };
enum class TrafficSignal { Green, Yellow, Red };

struct RoadSettings {
    RoadKind kind = RoadKind::Local;
    RoadStructure structure = RoadStructure::Ground;
    RoadSurface surface = RoadSurface::Asphalt;
    float width = 8.0f;
    float shoulderWidth = 0.75f;
    float sidewalkWidth = 1.5f;
    float laneWidth = 3.5f;
    float speedLimit = 13.9f;
    std::uint8_t lanesForward = 1;
    std::uint8_t lanesBackward = 1;
    bool sidewalks = true;
    bool centerLine = true;
    bool laneMarkings = true;
    bool barriers = true;
    float elevation = 0.0f;
    float bridgeClearance = 5.0f;
    float tunnelRadius = 5.0f;
};

struct RoadSpline {
    std::vector<Vec3> controlPoints;
    bool closed = false;
    bool valid() const;
    Vec3 evaluate(float t) const;
    Vec3 tangent(float t) const;
    std::vector<Vec3> sample(float spacing) const;
};

struct RoadVertex {
    Vec3 position{};
    Vec3 normal{0,1,0};
    Vec2 uv{};
    Vec3 color{0.12f,0.12f,0.12f};
};

struct RoadMesh {
    std::vector<RoadVertex> vertices;
    std::vector<std::uint32_t> indices;
    bool valid() const { return vertices.size() >= 3 && indices.size() >= 3; }
};

struct RoadLane {
    std::uint32_t id = 0;
    RoadId road = 0;
    std::uint8_t index = 0;
    bool forward = true;
    float width = 3.5f;
    float speedLimit = 13.9f;
    std::vector<Vec3> centerline;
    RoadNodeId startNode = 0;
    RoadNodeId endNode = 0;
};

struct RoadNode {
    RoadNodeId id = 0;
    Vec3 position{};
    std::vector<RoadId> connectedRoads;
    bool intersection = false;
    RoadMesh intersectionSurface;
    bool trafficSignal = false;
    TrafficSignal signal = TrafficSignal::Green;
    float signalTimer = 0.0f;
    float greenDuration = 18.0f;
    float yellowDuration = 3.0f;
    float redDuration = 18.0f;
};

struct RoadSegment {
    RoadId id = 0;
    RoadSpline spline;
    RoadSettings settings;
    RoadNodeId startNode = 0;
    RoadNodeId endNode = 0;
    std::vector<Vec3> sampledCenterline;
    RoadMesh surface;
    RoadMesh markings;
    RoadMesh sidewalks;
    RoadMesh barriers;
    RoadMesh tunnelLining;
    std::vector<RoadLane> lanes;
};

struct RoadBuildReport {
    bool success = false;
    std::string error;
    std::size_t sampleCount = 0;
    std::size_t laneCount = 0;
};

class RoadNetwork {
public:
    using TerrainSampler = std::function<float(float,float)>;
    RoadId addRoad(const RoadSpline& spline, const RoadSettings& settings,
                   std::string* error = nullptr);
    bool removeRoad(RoadId id);
    RoadSegment* road(RoadId id);
    const RoadSegment* road(RoadId id) const;
    const std::unordered_map<RoadNodeId,RoadNode>& nodes() const { return nodes_; }
    const std::unordered_map<RoadId,RoadSegment>& roads() const { return roads_; }
    const std::vector<RoadLane>& lanes() const { return lanes_; }
    bool rebuild(RoadId id, float sampleSpacing = 2.0f,
                 TerrainSampler terrain = {}, std::string* error = nullptr);
    bool rebuildAll(float sampleSpacing = 2.0f,
                    TerrainSampler terrain = {}, std::string* error = nullptr);
    bool setTrafficSignal(RoadNodeId node, bool enabled);
    void updateSignals(float deltaSeconds);
    std::vector<RoadNodeId> findRoute(RoadNodeId start, RoadNodeId destination) const;
    bool validate(std::string* error = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& data, std::string* error = nullptr);
private:
    RoadNodeId findOrCreateNode(Vec3 position);
    void rebuildConnections();
    void rebuildIntersectionGeometry(RoadNodeId node);
    std::unordered_map<RoadId,RoadSegment> roads_;
    std::unordered_map<RoadNodeId,RoadNode> nodes_;
    std::vector<RoadLane> lanes_;
    RoadId nextRoadId_ = 1;
    RoadNodeId nextNodeId_ = 1;
    std::uint32_t nextLaneId_ = 1;
};

struct VehicleAgent {
    std::uint32_t id = 0;
    RoadNodeId destination = 0;
    RoadNodeId currentNode = 0;
    std::uint32_t laneId = 0;
    std::size_t routeIndex = 0;
    float distanceOnLane = 0.0f;
    float speed = 0.0f;
    float maxAcceleration = 3.0f;
    float maxSpeed = 13.9f;
    float comfortableBrake = 5.0f;
    float desiredHeadway = 1.5f;
    float vehicleLength = 4.5f;
    Vec3 position{};
    Vec3 forward{0,0,1};
    bool active = true;
    std::vector<RoadNodeId> route;
};

class TrafficSimulation {
public:
    explicit TrafficSimulation(RoadNetwork& network) : network_(network) {}
    std::uint32_t spawn(RoadNodeId start, RoadNodeId destination,
                        float maxSpeed = 13.9f);
    bool remove(std::uint32_t vehicleId);
    void update(float deltaSeconds);
    const std::vector<VehicleAgent>& vehicles() const { return vehicles_; }
    bool setSignal(RoadNodeId node, bool enabled) { return network_.setTrafficSignal(node,enabled); }
private:
    bool assignLane(VehicleAgent& vehicle, RoadNodeId from, RoadNodeId to);
    RoadNetwork& network_;
    std::vector<VehicleAgent> vehicles_;
    std::uint32_t nextVehicleId_ = 1;
};

} // namespace meshy
