#include "Engine/World/RoadNetwork.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <queue>
#include <sstream>
#include <unordered_set>

namespace meshy {
namespace {
constexpr float kNodeSnap = 2.0f;
float distanceXZ(Vec3 a, Vec3 b) { return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.z-b.z)*(a.z-b.z)); }
Vec3 lerp(Vec3 a, Vec3 b, float t) { return a+(b-a)*t; }
Vec3 catmull(Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, float t) {
    const float t2=t*t, t3=t2*t;
    return (p1*2.0f + (p2-p0)*t +
        (p0*2.0f-p1*5.0f+p2*4.0f-p3)*t2 +
        (-p0+p1*3.0f-p2*3.0f+p3)*t3)*0.5f;
}
void addQuad(RoadMesh& mesh, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 color,
             float u0=0.0f,float u1=1.0f,float v0=0.0f,float v1=1.0f) {
    const auto base=static_cast<std::uint32_t>(mesh.vertices.size());
    const Vec3 normal=normalized(cross(b-a,d-a));
    mesh.vertices.push_back({a,normal,{u0,v0},color});
    mesh.vertices.push_back({b,normal,{u1,v0},color});
    mesh.vertices.push_back({c,normal,{u1,v1},color});
    mesh.vertices.push_back({d,normal,{u0,v1},color});
    mesh.indices.insert(mesh.indices.end(),{base,base+1,base+2,base,base+2,base+3});
}
}

bool RoadSpline::valid() const {
    if(controlPoints.size()<(closed?3U:2U)) return false;
    for(const auto& p:controlPoints)
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)) return false;
    return true;
}
Vec3 RoadSpline::evaluate(float t) const {
    if(!valid()) return {};
    const std::size_t segments=closed?controlPoints.size():controlPoints.size()-1;
    const float scaled=std::clamp(t,0.0f,1.0f)*static_cast<float>(segments);
    const std::size_t i=std::min(static_cast<std::size_t>(scaled),segments-1);
    const float local=scaled-static_cast<float>(i);
    auto point=[&](long index)->Vec3 {
        if(closed) { const long n=static_cast<long>(controlPoints.size()); index=(index%n+n)%n; return controlPoints[static_cast<std::size_t>(index)]; }
        return controlPoints[static_cast<std::size_t>(std::clamp(index,0L,static_cast<long>(controlPoints.size()-1)))];
    };
    return catmull(point(static_cast<long>(i)-1),point(static_cast<long>(i)),
                   point(static_cast<long>(i)+1),point(static_cast<long>(i)+2),local);
}
Vec3 RoadSpline::tangent(float t) const {
    const float a=std::max(0.0f,t-0.001f), b=std::min(1.0f,t+0.001f);
    return normalized(evaluate(b)-evaluate(a));
}
std::vector<Vec3> RoadSpline::sample(float spacing) const {
    std::vector<Vec3> result;
    if(!valid()||!(spacing>0.0f)) return result;
    const std::size_t segments=closed?controlPoints.size():controlPoints.size()-1;
    float controlLength=0.0f;
    for(std::size_t i=1;i<controlPoints.size();++i) controlLength+=length(controlPoints[i]-controlPoints[i-1]);
    if(closed) controlLength+=length(controlPoints.front()-controlPoints.back());
    const std::size_t count=std::max<std::size_t>(segments*8,
        static_cast<std::size_t>(std::ceil(controlLength/std::max(spacing,0.25f))));
    result.reserve(count+1);
    Vec3 previous=evaluate(0.0f); result.push_back(previous);
    for(std::size_t i=1;i<=count;++i) {
        const Vec3 p=evaluate(static_cast<float>(i)/static_cast<float>(count));
        if(lengthSquared(p-previous)>1.0e-8f) { result.push_back(p); previous=p; }
    }
    return result;
}

RoadNodeId RoadNetwork::findOrCreateNode(Vec3 position) {
    for(auto& pair:nodes_) if(distanceXZ(pair.second.position,position)<kNodeSnap &&
        std::abs(pair.second.position.y-position.y)<kNodeSnap) return pair.first;
    RoadNode node; node.id=nextNodeId_++; node.position=position;
    nodes_.emplace(node.id,node); return node.id;
}
RoadId RoadNetwork::addRoad(const RoadSpline& spline,const RoadSettings& settings,std::string* error) {
    if(!spline.valid()) { if(error)*error="Road spline needs at least two finite control points"; return 0; }
    if(!(settings.width>1.0f)||!(settings.laneWidth>1.0f)||settings.lanesForward+settings.lanesBackward==0||
       settings.laneWidth*static_cast<float>(settings.lanesForward+settings.lanesBackward)>settings.width+0.001f||
       !std::isfinite(settings.speedLimit)||settings.speedLimit<=0.0f) {
        if(error)*error="Invalid road width, lane width, lane count or speed limit"; return 0;
    }
    RoadSegment segment; segment.id=nextRoadId_++; segment.spline=spline; segment.settings=settings;
    segment.startNode=findOrCreateNode(spline.evaluate(0)); segment.endNode=findOrCreateNode(spline.evaluate(1));
    const RoadId id=segment.id; roads_.emplace(id,std::move(segment));
    rebuildConnections();
    for(const auto& entry:roads_) rebuild(entry.first,2.0f);
    return id;
}
bool RoadNetwork::removeRoad(RoadId id) {
    if(roads_.erase(id)==0) return false;
    rebuildConnections();
    for(const auto& entry:roads_) rebuild(entry.first,2.0f);
    for(auto it=nodes_.begin();it!=nodes_.end();) {
        if(it->second.connectedRoads.empty()) it=nodes_.erase(it); else ++it;
    }
    return true;
}
RoadSegment* RoadNetwork::road(RoadId id) { auto it=roads_.find(id); return it==roads_.end()?nullptr:&it->second; }
const RoadSegment* RoadNetwork::road(RoadId id) const { auto it=roads_.find(id); return it==roads_.end()?nullptr:&it->second; }
void RoadNetwork::rebuildConnections() {
    for(auto& p:nodes_) { p.second.connectedRoads.clear(); p.second.intersection=false; }
    lanes_.clear();
    for(auto& pair:roads_) {
        auto& r=pair.second;
        r.startNode=findOrCreateNode(r.spline.evaluate(0)); r.endNode=findOrCreateNode(r.spline.evaluate(1));
        nodes_[r.startNode].connectedRoads.push_back(r.id);
        nodes_[r.endNode].connectedRoads.push_back(r.id);
        r.lanes.clear();
    }
    for(auto& pair:nodes_) pair.second.intersection=pair.second.connectedRoads.size()>1;
}
bool RoadNetwork::rebuild(RoadId id,float sampleSpacing,TerrainSampler terrain,std::string* error) {
    RoadSegment* r=road(id);
    if(!r) { if(error)*error="Road ID does not exist"; return false; }
    if(!(sampleSpacing>0.0f)||!std::isfinite(sampleSpacing)) { if(error)*error="Sample spacing must be positive"; return false; }
    r->sampledCenterline=r->spline.sample(sampleSpacing);
    if(r->sampledCenterline.size()<2) { if(error)*error="Spline produced fewer than two samples"; return false; }
    for(auto& p:r->sampledCenterline) {
        p.y+=r->settings.elevation;
        if(terrain && r->settings.structure==RoadStructure::Ground) p.y=terrain(p.x,p.z)+r->settings.elevation+0.04f;
    }
    nodes_[r->startNode].position=r->sampledCenterline.front();
    nodes_[r->endNode].position=r->sampledCenterline.back();
    r->surface={}; r->markings={}; r->sidewalks={}; r->barriers={}; r->tunnelLining={}; r->lanes.clear();
    lanes_.erase(std::remove_if(lanes_.begin(),lanes_.end(),[&](const RoadLane& lane){return lane.road==id;}),lanes_.end());
    const float half=r->settings.width*0.5f;
    const Vec3 asphalt=r->settings.surface==RoadSurface::Concrete?Vec3{0.34f,0.35f,0.36f}:
        r->settings.surface==RoadSurface::Gravel?Vec3{0.39f,0.36f,0.30f}:
        r->settings.surface==RoadSurface::Cobblestone?Vec3{0.30f,0.30f,0.29f}:Vec3{0.105f,0.11f,0.12f};
    std::vector<Vec3> left,right;
    for(std::size_t i=0;i<r->sampledCenterline.size();++i) {
        const Vec3 tangent=normalized(r->sampledCenterline[std::min(i+1,r->sampledCenterline.size()-1)]-
            r->sampledCenterline[i==0?0:i-1]);
        const Vec3 side=normalized(Vec3{-tangent.z,0,tangent.x});
        left.push_back(r->sampledCenterline[i]+side*half);
        right.push_back(r->sampledCenterline[i]-side*half);
    }
    float distanceAlong=0.0f;
    for(std::size_t i=1;i<left.size();++i) {
        const float segmentLength=length(r->sampledCenterline[i]-r->sampledCenterline[i-1]);
        addQuad(r->surface,left[i-1],left[i],right[i],right[i-1],asphalt,0,distanceAlong+r->settings.width,0,segmentLength);
        distanceAlong+=segmentLength;
        if(r->settings.sidewalks) {
            const float sw=r->settings.sidewalkWidth;
            addQuad(r->sidewalks,left[i-1],left[i],left[i]+normalized(left[i]-r->sampledCenterline[i])*sw,
                    left[i-1]+normalized(left[i-1]-r->sampledCenterline[i-1])*sw,{0.42f,0.42f,0.40f});
            addQuad(r->sidewalks,right[i-1],right[i-1]+normalized(right[i-1]-r->sampledCenterline[i-1])*sw,
                    right[i]+normalized(right[i]-r->sampledCenterline[i])*sw,right[i],{0.42f,0.42f,0.40f});
        }
        if(r->settings.barriers && r->settings.structure==RoadStructure::Bridge) {
            const float h=1.0f;
            addQuad(r->barriers,left[i-1]+Vec3{0,0.05f,0},left[i-1]+Vec3{0,h,0},
                    left[i]+Vec3{0,h,0},left[i]+Vec3{0,0.05f,0},{0.65f,0.66f,0.68f});
            addQuad(r->barriers,right[i-1]+Vec3{0,0.05f,0},right[i-1]+Vec3{0,h,0},
                    right[i]+Vec3{0,h,0},right[i]+Vec3{0,0.05f,0},{0.65f,0.66f,0.68f});
        }
        if(r->settings.structure==RoadStructure::Tunnel) {
            const float radius=std::max(r->settings.tunnelRadius,half+0.5f);
            for(int arc=0;arc<12;++arc) {
                const float a0=kPi*static_cast<float>(arc)/12.0f;
                const float a1=kPi*static_cast<float>(arc+1)/12.0f;
                auto arch=[&](Vec3 center,Vec3 side,float angle) {
                    return center+side*(std::cos(angle)*half)+Vec3{0,std::sin(angle)*radius,0};
                };
                const Vec3 segmentTangent=normalized(r->sampledCenterline[i]-r->sampledCenterline[i-1]);
                const Vec3 side0{-segmentTangent.z,0,segmentTangent.x};
                const Vec3 side1=side0;
                addQuad(r->tunnelLining,arch(r->sampledCenterline[i-1],side0,a0),
                    arch(r->sampledCenterline[i-1],side0,a1),arch(r->sampledCenterline[i],side1,a1),
                    arch(r->sampledCenterline[i],side1,a0),{0.38f,0.39f,0.40f});
            }
        }
    }
    if(r->settings.laneMarkings) {
        const std::uint8_t total=r->settings.lanesForward+r->settings.lanesBackward;
        for(std::uint8_t lane=1;lane<total;++lane) {
            const float offset=-half+static_cast<float>(lane)*r->settings.laneWidth;
            for(std::size_t i=1;i<r->sampledCenterline.size();++i) {
                if((i/2)%2==1) continue;
                const Vec3 tangent=normalized(r->sampledCenterline[i]-r->sampledCenterline[i-1]);
                const Vec3 side{-tangent.z,0,tangent.x};
                const Vec3 a=r->sampledCenterline[i-1]+side*offset+Vec3{0,0.025f,0};
                const Vec3 b=r->sampledCenterline[i]+side*offset+Vec3{0,0.025f,0};
                const Vec3 halfLine=side*0.06f;
                addQuad(r->markings,a-halfLine,a+halfLine,b+halfLine,b-halfLine,
                        lane==r->settings.lanesForward?Vec3{1.0f,0.82f,0.12f}:Vec3{0.92f,0.92f,0.88f});
            }
        }
        if(r->settings.centerLine&&r->settings.lanesForward&&r->settings.lanesBackward) {
            for(std::size_t i=1;i<r->sampledCenterline.size();++i) {
                const Vec3 a=r->sampledCenterline[i-1]+Vec3{0,0.03f,0};
                const Vec3 b=r->sampledCenterline[i]+Vec3{0,0.03f,0};
                addQuad(r->markings,a+Vec3{-0.07f,0,0},a+Vec3{0.07f,0,0},
                        b+Vec3{0.07f,0,0},b+Vec3{-0.07f,0,0},{1.0f,0.72f,0.08f});
            }
        }
    }
    const std::uint8_t total=r->settings.lanesForward+r->settings.lanesBackward;
    for(std::uint8_t lane=0;lane<total;++lane) {
        RoadLane item; item.id=nextLaneId_++; item.road=id; item.index=lane;
        item.forward=lane<r->settings.lanesForward; item.width=r->settings.laneWidth;
        item.speedLimit=r->settings.speedLimit;
        const float offset=-half+(static_cast<float>(lane)+0.5f)*r->settings.laneWidth;
        for(std::size_t i=0;i<r->sampledCenterline.size();++i) {
            const Vec3 tangent=normalized(r->sampledCenterline[std::min(i+1,r->sampledCenterline.size()-1)]-
                r->sampledCenterline[i==0?0:i-1]);
            const Vec3 side{-tangent.z,0,tangent.x};
            item.centerline.push_back(r->sampledCenterline[i]+side*offset);
        }
        if(item.forward) { item.startNode=r->startNode; item.endNode=r->endNode; }
        else { item.startNode=r->endNode; item.endNode=r->startNode; std::reverse(item.centerline.begin(),item.centerline.end()); }
        r->lanes.push_back(item); lanes_.push_back(item);
    }
    for(const auto& nodeEntry:nodes_) rebuildIntersectionGeometry(nodeEntry.first);
    return true;
}
void RoadNetwork::rebuildIntersectionGeometry(RoadNodeId id) {
    auto it=nodes_.find(id); if(it==nodes_.end()) return;
    auto& node=it->second; node.intersectionSurface={};
    if(!node.intersection) return;
    float radius=2.0f;
    for(RoadId rid:node.connectedRoads) { const auto found=roads_.find(rid); if(found!=roads_.end()) radius=std::max(radius,found->second.settings.width*0.62f); }
    const Vec3 center=node.position+Vec3{0,0.045f,0};
    node.intersectionSurface.vertices.push_back({center,{0,1,0},{0.5f,0.5f},{0.13f,0.14f,0.15f}});
    constexpr int slices=24;
    for(int i=0;i<slices;++i) {
        const float angle=2.0f*kPi*static_cast<float>(i)/static_cast<float>(slices);
        const Vec3 p=center+Vec3{std::cos(angle)*radius,0,std::sin(angle)*radius};
        node.intersectionSurface.vertices.push_back({p,{0,1,0},{0.5f+0.5f*std::cos(angle),0.5f+0.5f*std::sin(angle)},{0.13f,0.14f,0.15f}});
    }
    for(int i=0;i<slices;++i) node.intersectionSurface.indices.insert(node.intersectionSurface.indices.end(),{0U,static_cast<std::uint32_t>((i+1)%slices+1),static_cast<std::uint32_t>(i+1)});
}
bool RoadNetwork::rebuildAll(float spacing,TerrainSampler terrain,std::string* error) {
    for(const auto& pair:roads_) if(!rebuild(pair.first,spacing,terrain,error)) return false;
    return true;
}
bool RoadNetwork::setTrafficSignal(RoadNodeId id,bool enabled) {
    auto it=nodes_.find(id); if(it==nodes_.end()) return false;
    it->second.trafficSignal=enabled; it->second.signal=TrafficSignal::Green; it->second.signalTimer=0;
    return true;
}
void RoadNetwork::updateSignals(float dt) {
    if(!(dt>0.0f)||!std::isfinite(dt)) return;
    for(auto& pair:nodes_) {
        auto& n=pair.second; if(!n.trafficSignal) continue;
        n.signalTimer+=dt;
        const float duration=n.signal==TrafficSignal::Green?n.greenDuration:
            n.signal==TrafficSignal::Yellow?n.yellowDuration:n.redDuration;
        if(n.signalTimer>=duration) {
            n.signalTimer=std::fmod(n.signalTimer,duration);
            n.signal=n.signal==TrafficSignal::Green?TrafficSignal::Yellow:
                n.signal==TrafficSignal::Yellow?TrafficSignal::Red:TrafficSignal::Green;
        }
    }
}
std::vector<RoadNodeId> RoadNetwork::findRoute(RoadNodeId start,RoadNodeId goal) const {
    if(!nodes_.count(start)||!nodes_.count(goal)) return {};
    using QueueItem=std::pair<float,RoadNodeId>;
    std::priority_queue<QueueItem,std::vector<QueueItem>,std::greater<QueueItem>> queue;
    std::unordered_map<RoadNodeId,float> cost;
    std::unordered_map<RoadNodeId,RoadNodeId> previous;
    cost[start]=0; queue.push({0,start});
    while(!queue.empty()) {
        const auto current=queue.top(); queue.pop();
        if(current.second==goal) break;
        if(current.first>cost[current.second]) continue;
        const auto& node=nodes_.at(current.second);
        for(RoadId rid:node.connectedRoads) {
            const auto& r=roads_.at(rid);
            RoadNodeId next=r.startNode==current.second?r.endNode:r.startNode;
            const bool drivable=std::any_of(r.lanes.begin(),r.lanes.end(),[&](const RoadLane& lane) {
                return lane.startNode==current.second && lane.endNode==next;
            });
            if(!drivable) continue;
            const float edge=length(r.spline.evaluate(1)-r.spline.evaluate(0));
            const float candidate=current.first+std::max(edge,0.01f);
            if(!cost.count(next)||candidate<cost[next]) {
                cost[next]=candidate; previous[next]=current.second; queue.push({candidate,next});
            }
        }
    }
    if(!cost.count(goal)) return {};
    std::vector<RoadNodeId> route;
    for(RoadNodeId n=goal;;n=previous[n]) { route.push_back(n); if(n==start) break; }
    std::reverse(route.begin(),route.end()); return route;
}
bool RoadNetwork::validate(std::string* error) const {
    for(const auto& pair:roads_) {
        const auto& r=pair.second;
        if(!r.spline.valid()||!nodes_.count(r.startNode)||!nodes_.count(r.endNode)) {
            if(error)*error="Road has invalid spline or endpoint node"; return false;
        }
        if(r.settings.width<=0||r.settings.laneWidth<=0||r.lanes.size()!=
            static_cast<std::size_t>(r.settings.lanesForward+r.settings.lanesBackward)) {
            if(error)*error="Road geometry or lane configuration is invalid"; return false;
        }
        for(const auto& lane:r.lanes) if(lane.centerline.size()<2) {
            if(error)*error="Lane has no usable centerline"; return false;
        }
    }
    return true;
}
std::string RoadNetwork::serialize() const {
    std::ostringstream out; out<<std::setprecision(9)<<"MESHY_ROADS 1 "<<roads_.size()<<"\n";
    for(const auto& pair:roads_) {
        const auto& r=pair.second; const auto& s=r.settings;
        out<<r.id<<' '<<static_cast<int>(r.spline.closed)<<' '<<static_cast<int>(s.kind)<<' '
           <<static_cast<int>(s.structure)<<' '<<static_cast<int>(s.surface)<<' '
           <<s.width<<' '<<s.shoulderWidth<<' '<<s.sidewalkWidth<<' '<<s.laneWidth<<' '
           <<s.speedLimit<<' '<<static_cast<int>(s.lanesForward)<<' '<<static_cast<int>(s.lanesBackward)<<' '
           <<static_cast<int>(s.sidewalks)<<' '<<static_cast<int>(s.centerLine)<<' '
           <<static_cast<int>(s.laneMarkings)<<' '<<static_cast<int>(s.barriers)<<' '
           <<s.elevation<<' '<<s.bridgeClearance<<' '<<s.tunnelRadius<<' '
           <<r.spline.controlPoints.size();
        for(const auto& p:r.spline.controlPoints) out<<' '<<p.x<<' '<<p.y<<' '<<p.z;
        out<<"\n";
    }
    return out.str();
}
bool RoadNetwork::deserialize(const std::string& data,std::string* error) {
    std::istringstream in(data); std::string magic; int version=0; std::size_t count=0;
    if(!(in>>magic>>version>>count)||magic!="MESHY_ROADS"||version!=1||count>100000) {
        if(error)*error="Unsupported or malformed road network header"; return false;
    }
    RoadNetwork parsed;
    for(std::size_t i=0;i<count;++i) {
        RoadSegment r; int closed,kind,structure,surface,sidewalks,center,markings,barriers;
        int forward,backward; std::size_t points;
        auto& s=r.settings;
        if(!(in>>r.id>>closed>>kind>>structure>>surface>>s.width>>s.shoulderWidth>>s.sidewalkWidth
             >>s.laneWidth>>s.speedLimit>>forward>>backward>>sidewalks>>center>>markings>>barriers
             >>s.elevation>>s.bridgeClearance>>s.tunnelRadius>>points)||points<2||points>100000) {
            if(error)*error="Malformed road record"; return false;
        }
        if(kind<0||kind>4||structure<0||structure>2||surface<0||surface>3||
           forward<0||forward>16||backward<0||backward>16) {
            if(error)*error="Road record contains invalid enum or lane values"; return false;
        }
        r.spline.closed=closed!=0; s.kind=static_cast<RoadKind>(kind);
        s.structure=static_cast<RoadStructure>(structure); s.surface=static_cast<RoadSurface>(surface);
        s.lanesForward=static_cast<std::uint8_t>(forward); s.lanesBackward=static_cast<std::uint8_t>(backward);
        s.sidewalks=sidewalks!=0; s.centerLine=center!=0; s.laneMarkings=markings!=0; s.barriers=barriers!=0;
        for(std::size_t p=0;p<points;++p) { Vec3 v; if(!(in>>v.x>>v.y>>v.z)) { if(error)*error="Truncated spline points"; return false; } r.spline.controlPoints.push_back(v); }
        if(!r.spline.valid()||r.id==0||parsed.roads_.count(r.id)) { if(error)*error="Invalid or duplicate road"; return false; }
        parsed.nextRoadId_=std::max(parsed.nextRoadId_,r.id+1);
        r.startNode=parsed.findOrCreateNode(r.spline.evaluate(0)); r.endNode=parsed.findOrCreateNode(r.spline.evaluate(1));
        parsed.roads_.emplace(r.id,std::move(r));
    }
    parsed.rebuildConnections();
    for(const auto& p:parsed.roads_) if(!parsed.rebuild(p.first,2.0f,{},error)) return false;
    *this=std::move(parsed); return validate(error);
}

std::uint32_t TrafficSimulation::spawn(RoadNodeId start,RoadNodeId destination,float maxSpeed) {
    if(!(maxSpeed>0.0f)||!std::isfinite(maxSpeed)) return 0;
    auto route=network_.findRoute(start,destination); if(route.size()<2) return 0;
    VehicleAgent v; v.id=nextVehicleId_++; v.currentNode=start; v.destination=destination;
    v.route=std::move(route); v.maxAcceleration=3.0f; v.speed=0; v.position=network_.nodes().at(start).position;
    if(!assignLane(v,v.route[0],v.route[1])) return 0;
    v.vehicleLength=4.5f; v.desiredHeadway=1.5f; v.maxSpeed=maxSpeed;
    vehicles_.push_back(std::move(v));
    return vehicles_.back().id;
}
bool TrafficSimulation::assignLane(VehicleAgent& v,RoadNodeId from,RoadNodeId to) {
    for(const auto& lane:network_.lanes()) if(lane.startNode==from&&lane.endNode==to) {
        v.laneId=lane.id; v.distanceOnLane=0; return true;
    }
    return false;
}
bool TrafficSimulation::remove(std::uint32_t id) {
    const auto old=vehicles_.size();
    vehicles_.erase(std::remove_if(vehicles_.begin(),vehicles_.end(),[&](const VehicleAgent& v){return v.id==id;}),vehicles_.end());
    return vehicles_.size()!=old;
}
void TrafficSimulation::update(float dt) {
    if(!(dt>0.0f)||!std::isfinite(dt)) return;
    network_.updateSignals(dt);
    for(auto& v:vehicles_) {
        if(!v.active||v.routeIndex+1>=v.route.size()) { v.active=false; continue; }
        const RoadLane* lane=nullptr;
        for(const auto& candidate:network_.lanes()) if(candidate.id==v.laneId) { lane=&candidate; break; }
        if(!lane||lane->centerline.size()<2) { v.active=false; continue; }
        float laneLength=0; for(std::size_t i=1;i<lane->centerline.size();++i) laneLength+=length(lane->centerline[i]-lane->centerline[i-1]);
        const float remaining=std::max(0.0f,laneLength-v.distanceOnLane);
        float targetSpeed=std::min(v.maxSpeed,lane->speedLimit);
        const RoadNode& nextNode=network_.nodes().at(lane->endNode);
        if(nextNode.trafficSignal&&nextNode.signal!=TrafficSignal::Green) targetSpeed=std::min(targetSpeed,std::sqrt(std::max(0.0f,2.0f*v.comfortableBrake*std::max(0.0f,remaining-2.0f))));
        float nearestGap=std::numeric_limits<float>::max();
        for(const auto& other:vehicles_) if(other.id!=v.id&&other.laneId==v.laneId&&other.active) {
            const float gap=other.distanceOnLane-v.distanceOnLane;
            if(gap>0.0f) nearestGap=std::min(nearestGap,gap-v.vehicleLength);
        }
        if(nearestGap<std::numeric_limits<float>::max()) {
            const float safeGap=std::max(0.0f,nearestGap-v.speed*v.desiredHeadway);
            targetSpeed=std::min(targetSpeed,std::sqrt(std::max(0.0f,2.0f*v.comfortableBrake*safeGap)));
        }
        const float acceleration=std::clamp((targetSpeed-v.speed)/std::max(dt,0.001f),-v.comfortableBrake,v.maxAcceleration);
        v.speed=std::clamp(v.speed+acceleration*dt,0.0f,targetSpeed);
        v.distanceOnLane+=v.speed*dt;
        while(v.distanceOnLane>=laneLength&&v.active) {
            v.distanceOnLane-=laneLength; ++v.routeIndex; v.currentNode=lane->endNode;
            if(v.routeIndex+1>=v.route.size()) { v.active=false; break; }
            if(!assignLane(v,v.route[v.routeIndex],v.route[v.routeIndex+1])) { v.active=false; break; }
            lane=nullptr;
            for(const auto& candidate:network_.lanes()) if(candidate.id==v.laneId) { lane=&candidate; break; }
            if(!lane) { v.active=false; break; }
            laneLength=0; for(std::size_t i=1;i<lane->centerline.size();++i) laneLength+=length(lane->centerline[i]-lane->centerline[i-1]);
        }
        if(lane&&v.active) {
            float d=v.distanceOnLane;
            for(std::size_t i=1;i<lane->centerline.size();++i) {
                const float segment=length(lane->centerline[i]-lane->centerline[i-1]);
                if(d<=segment) {
                    const float t=segment>1.0e-6f?d/segment:0.0f;
                    v.position=lerp(lane->centerline[i-1],lane->centerline[i],t);
                    v.forward=normalized(lane->centerline[i]-lane->centerline[i-1]); break;
                }
                d-=segment;
            }
        }
    }
}
} // namespace meshy
