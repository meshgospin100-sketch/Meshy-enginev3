#include "Engine/World/TerrainEditor.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>

namespace meshy {
namespace {
float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
std::uint32_t nextRandom(std::uint32_t& s) {
    s ^= s << 13U; s ^= s >> 17U; s ^= s << 5U; return s;
}
float random01(std::uint32_t& s) {
    return static_cast<float>(nextRandom(s) & 0x00ffffffU) / 16777215.0f;
}
}

bool TerrainHeightfield::setHeight(std::uint32_t x, std::uint32_t z, float value) {
    if (x >= width_ || z >= height_ || !std::isfinite(value)) return false;
    heights_[static_cast<std::size_t>(z) * width_ + x] = value;
    return true;
}

TerrainEditor::TerrainEditor(TerrainHeightfield& field) : field_(field) {
    const std::size_t count = static_cast<std::size_t>(field.width()) * field.height();
    for (auto& layer : paintWeights_) layer.assign(count, 0.0f);
}

std::size_t TerrainEditor::index(std::uint32_t x, std::uint32_t z) const {
    return static_cast<std::size_t>(z) * field_.width() + x;
}

float TerrainEditor::sampleGrid(float x, float z) const {
    if (field_.width() < 2 || field_.height() < 2) return 0.0f;
    x = std::clamp(x, 0.0f, static_cast<float>(field_.width()-1));
    z = std::clamp(z, 0.0f, static_cast<float>(field_.height()-1));
    const auto x0=static_cast<std::uint32_t>(x), z0=static_cast<std::uint32_t>(z);
    const auto x1=std::min(x0+1,field_.width()-1), z1=std::min(z0+1,field_.height()-1);
    const float tx=x-static_cast<float>(x0), tz=z-static_cast<float>(z0);
    const float a=field_.heightAt(x0,z0)*(1-tx)+field_.heightAt(x1,z0)*tx;
    const float b=field_.heightAt(x0,z1)*(1-tx)+field_.heightAt(x1,z1)*tx;
    return a*(1-tz)+b*tz;
}

bool TerrainEditor::apply(TerrainTool tool, float cx, float cz, float radius,
                          float strength, float target, std::uint32_t seed) {
    if (field_.width()<2 || field_.height()<2 || !std::isfinite(cx) ||
        !std::isfinite(cz) || !std::isfinite(radius) || radius<=0 ||
        !std::isfinite(strength) || !std::isfinite(target)) return false;
    const auto w=field_.width(), h=field_.height();
    std::vector<float> src(static_cast<std::size_t>(w)*h);
    for(std::uint32_t z=0;z<h;++z) for(std::uint32_t x=0;x<w;++x)
        src[index(x,z)]=field_.heightAt(x,z);
    auto at=[&](int x,int z) {
        x=std::clamp(x,0,static_cast<int>(w)-1);
        z=std::clamp(z,0,static_cast<int>(h)-1);
        return src[index(static_cast<std::uint32_t>(x),static_cast<std::uint32_t>(z))];
    };
    const int minX=std::max(0,static_cast<int>(std::floor(cx-radius)));
    const int maxX=std::min(static_cast<int>(w)-1,static_cast<int>(std::ceil(cx+radius)));
    const int minZ=std::max(0,static_cast<int>(std::floor(cz-radius)));
    const int maxZ=std::min(static_cast<int>(h)-1,static_cast<int>(std::ceil(cz+radius)));
    const float amount=std::clamp(strength,-2.0f,2.0f);
    std::vector<float> delta(src.size(),0.0f);
    if(tool==TerrainTool::HydraulicErosion || tool==TerrainTool::ThermalErosion ||
       tool==TerrainTool::Weathering) {
        const int iterations=tool==TerrainTool::HydraulicErosion?18:8;
        for(int pass=0;pass<iterations;++pass) {
            std::fill(delta.begin(),delta.end(),0.0f);
            for(int z=minZ;z<=maxZ;++z) for(int x=minX;x<=maxX;++x) {
                const float dx=x-cx,dz=z-cz,dist=std::sqrt(dx*dx+dz*dz);
                if(dist>radius) continue;
                const float fall=std::pow(std::max(0.0f,1.0f-dist/radius),2.0f);
                const std::size_t i=index(static_cast<std::uint32_t>(x),static_cast<std::uint32_t>(z));
                float bestDrop=0.0f; int bx=x,bz=z;
                const int ox[4]={-1,1,0,0}, oz[4]={0,0,-1,1};
                for(int n=0;n<4;++n) {
                    const float drop=src[i]-at(x+ox[n],z+oz[n]);
                    if(drop>bestDrop){bestDrop=drop;bx=x+ox[n];bz=z+oz[n];}
                }
                if(tool==TerrainTool::HydraulicErosion) {
                    const float erode=std::min(src[i]*0.0f+0.025f*std::abs(amount)*fall,
                                               bestDrop*0.18f);
                    delta[i]-=erode;
                    if(bestDrop>0.0f) delta[index(static_cast<std::uint32_t>(bx),static_cast<std::uint32_t>(bz))]+=erode*0.72f;
                } else {
                    float sum=0.0f; int count=0;
                    for(int n=0;n<4;++n) {
                        const float d=src[i]-at(x+ox[n],z+oz[n]);
                        if(d>0.035f){sum+=d;++count;}
                    }
                    if(count>0) delta[i]-=std::min(sum*0.035f*std::abs(amount)*fall,0.08f);
                    if(tool==TerrainTool::Weathering) {
                        const float avg=(at(x-1,z)+at(x+1,z)+at(x,z-1)+at(x,z+1))*0.25f;
                        delta[i]+=(avg-src[i])*0.025f*std::abs(amount)*fall;
                    }
                }
            }
            for(std::size_t i=0;i<src.size();++i) src[i]+=delta[i];
        }
        for(std::uint32_t z=0;z<h;++z) for(std::uint32_t x=0;x<w;++x)
            if(!field_.setHeight(x,z,src[index(x,z)])) return false;
        markChanged(); return true;
    }

    for(int z=minZ;z<=maxZ;++z) for(int x=minX;x<=maxX;++x) {
        const float dx=x-cx,dz=z-cz,dist=std::sqrt(dx*dx+dz*dz);
        if(dist>radius) continue;
        const float t=clamp01(1.0f-dist/radius);
        const float fall=t*t*(3.0f-2.0f*t);
        const std::size_t i=index(static_cast<std::uint32_t>(x),static_cast<std::uint32_t>(z));
        const float old=src[i];
        float value=old;
        switch(tool) {
            case TerrainTool::Raise: value+=amount*fall; break;
            case TerrainTool::Lower: value-=amount*fall; break;
            case TerrainTool::Smooth: {
                const float avg=(at(x-2,z-2)+2*at(x-1,z-2)+at(x,z-2)+
                    2*at(x+1,z-2)+at(x+2,z-2)+2*at(x-2,z-1)+
                    4*at(x-1,z-1)+2*at(x,z-1)+4*at(x+1,z-1)+2*at(x+2,z-1)+
                    at(x-2,z)+2*at(x-1,z)+4*at(x,z)+2*at(x+1,z)+at(x+2,z)+
                    2*at(x-2,z+1)+4*at(x-1,z+1)+2*at(x,z+1)+4*at(x+1,z+1)+2*at(x+2,z+1)+
                    at(x-2,z+2)+2*at(x-1,z+2)+at(x,z+2)+2*at(x+1,z+2)+at(x+2,z+2))/49.0f;
                value=old+(avg-old)*clamp01(std::abs(amount)*fall); break;
            }
            case TerrainTool::Flatten: value=old+(target-old)*clamp01(std::abs(amount)*fall); break;
            case TerrainTool::Ramp: {
                const float start=sampleGrid(cx-radius,cz), end=sampleGrid(cx+radius,cz);
                value=old+(start+(end-start)*clamp01((dx+radius)/(2*radius))-old)*fall; break;
            }
            case TerrainTool::Terrace: {
                const float step=std::max(0.05f,std::abs(amount));
                const float terraced=std::round((old-target)/step)*step+target;
                value=old+(terraced-old)*fall; break;
            }
            case TerrainTool::Noise: {
                std::uint32_t s=seed ^ (static_cast<std::uint32_t>(x)*0x9e3779b9U) ^
                    (static_cast<std::uint32_t>(z)*0x85ebca6bU);
                const float n=random01(s)*2.0f-1.0f;
                value=old+n*amount*fall; break;
            }
            case TerrainTool::Ridge: {
                const float ridge=std::max(0.0f,1.0f-std::abs(dist-radius*0.48f)/(radius*0.22f));
                value=old+std::abs(amount)*ridge*fall; break;
            }
            case TerrainTool::Valley: {
                const float valley=std::max(0.0f,1.0f-std::abs(dist-radius*0.48f)/(radius*0.22f));
                value=old-std::abs(amount)*valley*fall; break;
            }
            case TerrainTool::Slope: {
                const float gx=(at(x+1,z)-at(x-1,z))*0.5f;
                const float gz=(at(x,z+1)-at(x,z-1))*0.5f;
                value=old-(gx+gz)*amount*0.1f*fall; break;
            }
            default: break;
        }
        if(!field_.setHeight(static_cast<std::uint32_t>(x),static_cast<std::uint32_t>(z),value)) return false;
    }
    markChanged(); return true;
}

bool TerrainEditor::paint(TerrainPaintLayer layer,float cx,float cz,float radius,
                          float strength,bool erase) {
    const auto li=static_cast<std::size_t>(layer);
    if(li>=static_cast<std::size_t>(TerrainPaintLayer::Count)||!std::isfinite(radius)||
       radius<=0||!std::isfinite(strength)) return false;
    auto& weights=paintWeights_[li];
    if(weights.size()!=static_cast<std::size_t>(field_.width())*field_.height())
        weights.assign(static_cast<std::size_t>(field_.width())*field_.height(),0.0f);
    for(std::uint32_t z=0;z<field_.height();++z) for(std::uint32_t x=0;x<field_.width();++x) {
        const float dx=x-cx,dz=z-cz,d=std::sqrt(dx*dx+dz*dz);
        if(d>radius) continue;
        const float t=clamp01(1.0f-d/radius);
        const float delta=std::abs(strength)*t*t*(3.0f-2.0f*t);
        weights[index(x,z)]=clamp01(weights[index(x,z)]+(erase?-delta:delta));
    }
    markChanged(); return true;
}

float TerrainEditor::paintWeight(TerrainPaintLayer layer,std::uint32_t x,std::uint32_t z) const {
    const auto li=static_cast<std::size_t>(layer);
    if(li>=static_cast<std::size_t>(TerrainPaintLayer::Count)||x>=field_.width()||z>=field_.height()) return 0;
    const auto& weights=paintWeights_[li];
    return weights.size()==static_cast<std::size_t>(field_.width())*field_.height()?weights[index(x,z)]:0;
}

bool TerrainEditor::scatter(TerrainFoliageType type,float minX,float minZ,float maxX,float maxZ,
                            float spacing,float density,std::uint32_t seed) {
    if(!std::isfinite(minX)||!std::isfinite(minZ)||!std::isfinite(maxX)||!std::isfinite(maxZ)||
       !std::isfinite(spacing)||spacing<=0||!std::isfinite(density)||density<0||density>1||
       minX>maxX||minZ>maxZ) return false;
    std::uint32_t state=seed?seed:1;
    const float step=std::max(spacing,0.1f);
    const std::size_t limit=250000;
    for(float z=minZ;z<=maxZ&&foliage_.size()<limit;z+=step)
        for(float x=minX;x<=maxX&&foliage_.size()<limit;x+=step) {
            if(random01(state)>density) continue;
            const float px=x+(random01(state)-0.5f)*step;
            const float pz=z+(random01(state)-0.5f)*step;
            const float gx=px/field_.cellSize(),gz=pz/field_.cellSize();
            TerrainFoliageInstance item;
            item.type=type; item.position={px, sampleGrid(gx,gz), pz};
            item.scale=0.75f+random01(state)*0.7f;
            item.yaw=random01(state)*6.2831853f; item.seed=state;
            foliage_.push_back(item);
        }
    markChanged(); return true;
}

void TerrainEditor::clearFoliage(TerrainFoliageType type) {
    foliage_.erase(std::remove_if(foliage_.begin(),foliage_.end(),
        [type](const TerrainFoliageInstance& f){return f.type==type;}),foliage_.end());
    markChanged();
}

std::vector<TerrainChunk> TerrainEditor::buildChunks(std::uint32_t quads) const {
    std::vector<TerrainChunk> out;
    if(quads==0||field_.width()<2||field_.height()<2) return out;
    const auto w=field_.width(),h=field_.height();
    for(std::uint32_t z0=0;z0<h-1;z0+=quads) for(std::uint32_t x0=0;x0<w-1;x0+=quads) {
        TerrainChunk c; c.x=x0;c.z=z0;c.width=std::min(quads,w-1-x0)+1;c.height=std::min(quads,h-1-z0)+1;
        c.mesh.vertices.reserve(static_cast<std::size_t>(c.width)*c.height);
        for(std::uint32_t z=0;z<c.height;++z) for(std::uint32_t x=0;x<c.width;++x) {
            const auto gx=x0+x,gz=z0+z;
            const float dx=(sampleGrid(static_cast<float>(gx+1),static_cast<float>(gz))-sampleGrid(static_cast<float>(gx)-1,static_cast<float>(gz)))/(2*field_.cellSize());
            const float dz=(sampleGrid(static_cast<float>(gx),static_cast<float>(gz+1))-sampleGrid(static_cast<float>(gx),static_cast<float>(gz)-1))/(2*field_.cellSize());
            const Vec3 n=normalized(Vec3{-dx,1,-dz});
            c.mesh.vertices.push_back({{gx*field_.cellSize(),field_.heightAt(gx,gz),gz*field_.cellSize()},n,
                {static_cast<float>(gx)/(w-1),static_cast<float>(gz)/(h-1)}});
        }
        for(std::uint32_t z=0;z+1<c.height;++z) for(std::uint32_t x=0;x+1<c.width;++x) {
            const auto a=static_cast<std::uint16_t>(z*c.width+x),b=static_cast<std::uint16_t>(a+1),
                d=static_cast<std::uint16_t>((z+1)*c.width+x+1),cc=static_cast<std::uint16_t>(a+c.width);
            c.mesh.indices.insert(c.mesh.indices.end(),{a,cc,b,b,cc,d});
        }
        out.push_back(std::move(c));
    }
    return out;
}

bool TerrainEditor::saveHeightmap(const std::string& path) const {
    std::ofstream f(path,std::ios::binary); if(!f)return false;
    const std::uint32_t magic=0x4853594dU,w=field_.width(),h=field_.height();
    const float cell=field_.cellSize();
    f.write(reinterpret_cast<const char*>(&magic),4);f.write(reinterpret_cast<const char*>(&w),4);
    f.write(reinterpret_cast<const char*>(&h),4);f.write(reinterpret_cast<const char*>(&cell),4);
    for(std::uint32_t z=0;z<h;++z)for(std::uint32_t x=0;x<w;++x){const float v=field_.heightAt(x,z);f.write(reinterpret_cast<const char*>(&v),4);}
    return static_cast<bool>(f);
}

bool TerrainEditor::loadHeightmap(const std::string& path) {
    std::ifstream f(path,std::ios::binary);if(!f)return false;
    std::uint32_t magic=0,w=0,h=0;float cell=0;
    f.read(reinterpret_cast<char*>(&magic),4);f.read(reinterpret_cast<char*>(&w),4);
    f.read(reinterpret_cast<char*>(&h),4);f.read(reinterpret_cast<char*>(&cell),4);
    if(!f||magic!=0x4853594dU||w<2||h<2||w>255||h>255||!std::isfinite(cell)||cell<=0)return false;
    std::vector<float> values(static_cast<std::size_t>(w)*h);
    f.read(reinterpret_cast<char*>(values.data()),static_cast<std::streamsize>(values.size()*sizeof(float)));
    if(!f||!std::all_of(values.begin(),values.end(),[](float v){return std::isfinite(v);}))return false;
    if(!field_.create(w,h,cell))return false;
    for(std::uint32_t z=0;z<h;++z)for(std::uint32_t x=0;x<w;++x)field_.setHeight(x,z,values[index(x,z)]);
    for(auto& layer:paintWeights_)layer.assign(values.size(),0);
    foliage_.clear();markChanged();return true;
}


bool TerrainEditor::saveState(const std::string& path) const {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    const std::uint32_t magic = 0x3353544dU; // MTS3
    const std::uint32_t version = 1;
    const std::uint32_t w = field_.width(), h = field_.height();
    const float cell = field_.cellSize();
    auto write = [&f](const auto& value) {
        f.write(reinterpret_cast<const char*>(&value), sizeof(value));
        return static_cast<bool>(f);
    };
    if (!write(magic) || !write(version) || !write(w) || !write(h) || !write(cell)) return false;
    for (std::uint32_t z=0; z<h; ++z) for (std::uint32_t x=0; x<w; ++x) {
        const float value = field_.heightAt(x,z);
        if (!std::isfinite(value) || !write(value)) return false;
    }
    for (std::size_t layer=0; layer<static_cast<std::size_t>(TerrainPaintLayer::Count); ++layer) {
        for (std::uint32_t z=0; z<h; ++z) for (std::uint32_t x=0; x<w; ++x) {
            const float value = paintWeight(static_cast<TerrainPaintLayer>(layer),x,z);
            if (!write(value)) return false;
        }
    }
    const std::uint32_t count = static_cast<std::uint32_t>(foliage_.size());
    if (foliage_.size() > 250000U || !write(count)) return false;
    for (const auto& item : foliage_) {
        const std::uint8_t type = static_cast<std::uint8_t>(item.type);
        if (!write(type) || !write(item.position.x) || !write(item.position.y) ||
            !write(item.position.z) || !write(item.scale) || !write(item.yaw) ||
            !write(item.seed)) return false;
    }
    return static_cast<bool>(f);
}

bool TerrainEditor::loadState(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    auto read = [&f](auto& value) {
        f.read(reinterpret_cast<char*>(&value), sizeof(value));
        return static_cast<bool>(f);
    };
    std::uint32_t magic=0, version=0, w=0, h=0;
    float cell=0;
    if (!read(magic) || !read(version) || !read(w) || !read(h) || !read(cell) ||
        magic != 0x3353544dU || version != 1 || w < 2 || h < 2 ||
        w > 255 || h > 255 || !std::isfinite(cell) || cell <= 0.0f) return false;
    const std::size_t sampleCount = static_cast<std::size_t>(w) * h;
    std::vector<float> heights(sampleCount);
    std::vector<std::vector<float>> weights(static_cast<std::size_t>(TerrainPaintLayer::Count),
                                             std::vector<float>(sampleCount));
    for (float& value : heights)
        if (!read(value) || !std::isfinite(value)) return false;
    for (auto& layer : weights) for (float& value : layer)
        if (!read(value) || !std::isfinite(value) || value < 0.0f || value > 1.0f) return false;
    std::uint32_t count=0;
    if (!read(count) || count > 250000U) return false;
    std::vector<TerrainFoliageInstance> foliage;
    foliage.reserve(count);
    for (std::uint32_t i=0; i<count; ++i) {
        TerrainFoliageInstance item;
        std::uint8_t type=0;
        if (!read(type) || type > static_cast<std::uint8_t>(TerrainFoliageType::Rock) ||
            !read(item.position.x) || !read(item.position.y) || !read(item.position.z) ||
            !read(item.scale) || !read(item.yaw) || !read(item.seed) ||
            !std::isfinite(item.position.x) || !std::isfinite(item.position.y) ||
            !std::isfinite(item.position.z) || !std::isfinite(item.scale) ||
            item.scale <= 0.0f || !std::isfinite(item.yaw)) return false;
        item.type = static_cast<TerrainFoliageType>(type);
        foliage.push_back(item);
    }
    if (f.peek() != std::char_traits<char>::eof()) return false;
    if (!field_.create(w,h,cell)) return false;
    for (std::uint32_t z=0; z<h; ++z) for (std::uint32_t x=0; x<w; ++x)
        field_.setHeight(x,z,heights[static_cast<std::size_t>(z)*w+x]);
    for (std::size_t layer = 0; layer < weights.size(); ++layer)\n        paintWeights_[layer] = std::move(weights[layer]);
    foliage_ = std::move(foliage);
    markChanged();
    return true;
}

bool TerrainEditor::exportHeightmapPgm(const std::string& path) const {
    std::ofstream f(path,std::ios::binary);if(!f)return false;
    float lo=std::numeric_limits<float>::max(),hi=std::numeric_limits<float>::lowest();
    for(std::uint32_t z=0;z<field_.height();++z)for(std::uint32_t x=0;x<field_.width();++x){const float v=field_.heightAt(x,z);lo=std::min(lo,v);hi=std::max(hi,v);}
    f<<"P5\n"<<field_.width()<<" "<<field_.height()<<"\n255\n";
    for(std::uint32_t z=0;z<field_.height();++z)for(std::uint32_t x=0;x<field_.width();++x){
        const float t=hi>lo?(field_.heightAt(x,z)-lo)/(hi-lo):0.5f;
        const unsigned char v=static_cast<unsigned char>(std::round(clamp01(t)*255));f.write(reinterpret_cast<const char*>(&v),1);
    }
    return static_cast<bool>(f);
}

bool TerrainEditor::importHeightmapPgm(const std::string& path) {
    std::ifstream f(path,std::ios::binary);if(!f)return false;
    std::string magic;std::uint32_t w=0,h=0,maxv=0;f>>magic>>w>>h>>maxv;f.get();
    if(magic!="P5"||w<2||h<2||w>255||h>255||maxv!=255)return false;
    std::vector<unsigned char> pixels(static_cast<std::size_t>(w)*h);
    f.read(reinterpret_cast<char*>(pixels.data()),static_cast<std::streamsize>(pixels.size()));if(!f)return false;
    if(!field_.create(w,h,field_.cellSize()))return false;
    for(std::uint32_t z=0;z<h;++z)for(std::uint32_t x=0;x<w;++x)field_.setHeight(x,z,static_cast<float>(pixels[index(x,z)])/255.0f*20.0f);
    for(auto& layer:paintWeights_)layer.assign(pixels.size(),0);foliage_.clear();markChanged();return true;
}

float TerrainEditor::groundHeight(float x,float z) const {
    if(!std::isfinite(x)||!std::isfinite(z)||field_.cellSize()<=0)return 0;
    return sampleGrid(x/field_.cellSize(),z/field_.cellSize());
}

Vec3 TerrainEditor::groundNormal(float x,float z) const {
    const float s=field_.cellSize();
    const float dx=(groundHeight(x+s,z)-groundHeight(x-s,z))/(2*s);
    const float dz=(groundHeight(x,z+s)-groundHeight(x,z-s))/(2*s);
    return normalized(Vec3{-dx,1,-dz});
}

TerrainRayHit TerrainEditor::raycast(Vec3 origin,Vec3 direction,float maxDistance,float step) const {
    TerrainRayHit hit;
    if(!std::isfinite(maxDistance)||maxDistance<=0||!std::isfinite(step)||step<=0)return hit;
    const float len=length(direction);if(len<=1e-7f)return hit;direction=direction/len;
    float previous=origin.y-groundHeight(origin.x,origin.z);
    for(float t=step;t<=maxDistance;t+=step) {
        const Vec3 p=origin+direction*t;const float d=p.y-groundHeight(p.x,p.z);
        if(previous>=0&&d<=0){hit.hit=true;hit.distance=t;hit.point={p.x,groundHeight(p.x,p.z),p.z};hit.normal=groundNormal(p.x,p.z);return hit;}
        previous=d;
    }
    return hit;
}

MeshData TerrainEditor::collisionMesh() const { return field_.buildMesh(); }
bool TerrainEditor::updateCollisionMesh(MeshData& destination) const {
    destination=collisionMesh();return !destination.vertices.empty()&&!destination.indices.empty();
}

} // namespace meshy
