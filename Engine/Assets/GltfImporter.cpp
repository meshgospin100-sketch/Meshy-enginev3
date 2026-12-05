#include "Engine/Assets/GltfImporter.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <utility>

namespace meshy {
namespace {

struct Json {
    enum class Kind { Null, Boolean, Number, String, Array, Object };
    Kind kind = Kind::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<Json> array;
    std::map<std::string,Json> object;

    const Json& get(const std::string& key) const {
        static const Json missing{};
        const auto it=object.find(key);
        return it==object.end() ? missing : it->second;
    }
    const Json& at(std::size_t index) const {
        static const Json missing{};
        return index<array.size() ? array[index] : missing;
    }
    std::size_t size() const {
        return kind==Kind::Array ? array.size() :
               kind==Kind::Object ? object.size() : 0;
    }
    double asNumber(double fallback=0.0) const {
        return kind==Kind::Number ? number : fallback;
    }
    std::string asString(const std::string& fallback={}) const {
        return kind==Kind::String ? string : fallback;
    }
};

bool fail(std::string* error,const std::string& message) {
    if(error) *error=message;
    return false;
}

void appendUtf8(std::string& out,unsigned value) {
    if(value<=0x7fU) out.push_back(static_cast<char>(value));
    else if(value<=0x7ffU) {
        out.push_back(static_cast<char>(0xc0U|(value>>6U)));
        out.push_back(static_cast<char>(0x80U|(value&0x3fU)));
    } else {
        out.push_back(static_cast<char>(0xe0U|(value>>12U)));
        out.push_back(static_cast<char>(0x80U|((value>>6U)&0x3fU)));
        out.push_back(static_cast<char>(0x80U|(value&0x3fU)));
    }
}

class JsonParser {
public:
    explicit JsonParser(const std::string& text):text_(text){}
    bool parse(Json& out) {
        skip();
        if(!value(out,0)) return false;
        skip();
        return cursor_==text_.size();
    }
private:
    void skip() {
        while(cursor_<text_.size() &&
              std::isspace(static_cast<unsigned char>(text_[cursor_]))) ++cursor_;
    }
    bool stringValue(std::string& out) {
        if(cursor_>=text_.size() || text_[cursor_]!='"') return false;
        ++cursor_;
        out.clear();
        while(cursor_<text_.size()) {
            const char c=text_[cursor_++];
            if(c=='"') return true;
            if(static_cast<unsigned char>(c)<0x20U) return false;
            if(c!='\\') { out.push_back(c); continue; }
            if(cursor_>=text_.size()) return false;
            const char escaped=text_[cursor_++];
            switch(escaped) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    if(cursor_+4>text_.size()) return false;
                    unsigned code=0;
                    for(int i=0;i<4;++i) {
                        const char h=text_[cursor_++];
                        code<<=4U;
                        if(h>='0'&&h<='9') code+=static_cast<unsigned>(h-'0');
                        else if(h>='a'&&h<='f') code+=static_cast<unsigned>(h-'a'+10);
                        else if(h>='A'&&h<='F') code+=static_cast<unsigned>(h-'A'+10);
                        else return false;
                    }
                    appendUtf8(out,code);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }
    bool value(Json& out,unsigned depth) {
        if(depth>128) return false;
        skip();
        if(cursor_>=text_.size()) return false;
        const char c=text_[cursor_];
        if(c=='{') {
            ++cursor_; out.kind=Json::Kind::Object; skip();
            if(cursor_<text_.size()&&text_[cursor_]=='}') {++cursor_;return true;}
            while(cursor_<text_.size()) {
                skip(); std::string key;
                if(!stringValue(key)) return false;
                skip();
                if(cursor_>=text_.size()||text_[cursor_++]!=':') return false;
                Json child;
                if(!value(child,depth+1)) return false;
                if(!out.object.emplace(std::move(key),std::move(child)).second) return false;
                skip();
                if(cursor_>=text_.size()) return false;
                const char delimiter=text_[cursor_++];
                if(delimiter=='}') return true;
                if(delimiter!=',') return false;
            }
            return false;
        }
        if(c=='[') {
            ++cursor_; out.kind=Json::Kind::Array; skip();
            if(cursor_<text_.size()&&text_[cursor_]==']') {++cursor_;return true;}
            while(cursor_<text_.size()) {
                Json child;
                if(!value(child,depth+1)) return false;
                out.array.push_back(std::move(child));
                skip();
                if(cursor_>=text_.size()) return false;
                const char delimiter=text_[cursor_++];
                if(delimiter==']') return true;
                if(delimiter!=',') return false;
            }
            return false;
        }
        if(c=='"') { out.kind=Json::Kind::String; return stringValue(out.string); }
        if(text_.compare(cursor_,4,"true")==0) {
            cursor_+=4; out.kind=Json::Kind::Boolean; out.boolean=true; return true;
        }
        if(text_.compare(cursor_,5,"false")==0) {
            cursor_+=5; out.kind=Json::Kind::Boolean; out.boolean=false; return true;
        }
        if(text_.compare(cursor_,4,"null")==0) { cursor_+=4; return true; }
        char* end=nullptr;
        const char* start=text_.c_str()+cursor_;
        const double number=std::strtod(start,&end);
        if(end==start || !std::isfinite(number)) return false;
        cursor_+=static_cast<std::size_t>(end-start);
        out.kind=Json::Kind::Number; out.number=number;
        return true;
    }
    const std::string& text_;
    std::size_t cursor_=0;
};

std::uint32_t numberU32(const Json& value,std::uint32_t fallback=0) {
    const double n=value.asNumber(static_cast<double>(fallback));
    if(n<0.0 || n>4294967295.0 || std::floor(n)!=n) return fallback;
    return static_cast<std::uint32_t>(n);
}

bool readFile(const std::string& path,std::vector<std::uint8_t>& out) {
    std::ifstream input(path,std::ios::binary);
    if(!input) return false;
    out.assign(std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>());
    return !input.bad();
}

std::string directoryOf(const std::string& path) {
    const std::size_t slash=path.find_last_of("/\\");
    return slash==std::string::npos ? std::string{} : path.substr(0,slash+1);
}

int base64Digit(char c) {
    if(c>='A'&&c<='Z') return c-'A';
    if(c>='a'&&c<='z') return c-'a'+26;
    if(c>='0'&&c<='9') return c-'0'+52;
    if(c=='+') return 62;
    if(c=='/') return 63;
    return -1;
}

bool decodeDataUri(const std::string& uri,std::vector<std::uint8_t>& bytes,
                   std::string* mime=nullptr) {
    if(uri.rfind("data:",0)!=0) return false;
    const std::size_t comma=uri.find(',');
    if(comma==std::string::npos || uri.substr(0,comma).find(";base64")==std::string::npos)
        return false;
    if(mime) {
        const std::size_t semi=uri.find(';');
        *mime=uri.substr(5,semi==std::string::npos?comma-5:semi-5);
    }
    std::vector<std::uint8_t> result;
    unsigned accumulator=0;
    int bits=-8;
    for(std::size_t i=comma+1;i<uri.size();++i) {
        const char c=uri[i];
        if(c=='=') break;
        const int digit=base64Digit(c);
        if(digit<0) continue;
        accumulator=(accumulator<<6U)|static_cast<unsigned>(digit);
        bits+=6;
        if(bits>=0) {
            result.push_back(static_cast<std::uint8_t>((accumulator>>bits)&0xffU));
            bits-=8;
        }
    }
    bytes=std::move(result);
    return true;
}

struct BufferView {
    std::uint32_t buffer=0;
    std::size_t offset=0;
    std::size_t length=0;
    std::size_t stride=0;
};

struct Accessor {
    std::int32_t view=-1;
    std::size_t offset=0;
    std::size_t count=0;
    std::uint32_t componentType=0;
    bool normalized=false;
    std::string type;
};

std::size_t componentSize(std::uint32_t type) {
    switch(type) {
        case 5120: case 5121: return 1;
        case 5122: case 5123: return 2;
        case 5125: case 5126: return 4;
        default: return 0;
    }
}

std::size_t componentCount(const std::string& type) {
    if(type=="SCALAR") return 1;
    if(type=="VEC2") return 2;
    if(type=="VEC3") return 3;
    if(type=="VEC4" || type=="MAT2") return 4;
    if(type=="MAT3") return 9;
    if(type=="MAT4") return 16;
    return 0;
}

float readComponent(const std::uint8_t* data,std::uint32_t type,bool normalized) {
    if(type==5126) { float v; std::memcpy(&v,data,4); return v; }
    if(type==5120) {
        std::int8_t v; std::memcpy(&v,data,1);
        return normalized ? std::max(-1.0f,static_cast<float>(v)/127.0f) : static_cast<float>(v);
    }
    if(type==5121) {
        const std::uint8_t v=*data;
        return normalized ? static_cast<float>(v)/255.0f : static_cast<float>(v);
    }
    if(type==5122) {
        std::int16_t v; std::memcpy(&v,data,2);
        return normalized ? std::max(-1.0f,static_cast<float>(v)/32767.0f) : static_cast<float>(v);
    }
    if(type==5123) {
        std::uint16_t v; std::memcpy(&v,data,2);
        return normalized ? static_cast<float>(v)/65535.0f : static_cast<float>(v);
    }
    std::uint32_t v; std::memcpy(&v,data,4);
    return normalized ? static_cast<float>(static_cast<double>(v)/4294967295.0) :
                        static_cast<float>(v);
}

struct Reader {
    std::vector<std::vector<std::uint8_t>> buffers;
    std::vector<BufferView> views;
    std::vector<Accessor> accessors;

    bool floats(std::int32_t index,std::vector<float>& out,std::size_t& components,
                std::string* error) const {
        if(index<0 || static_cast<std::size_t>(index)>=accessors.size())
            return fail(error,"glTF references an invalid accessor");
        const Accessor& accessor=accessors[static_cast<std::size_t>(index)];
        components=componentCount(accessor.type);
        const std::size_t size=componentSize(accessor.componentType);
        if(!components || !size || accessor.view<0 ||
           static_cast<std::size_t>(accessor.view)>=views.size())
            return fail(error,"Unsupported or bufferless glTF accessor");
        const BufferView& view=views[static_cast<std::size_t>(accessor.view)];
        if(view.buffer>=buffers.size()) return fail(error,"Accessor buffer index is invalid");
        const auto& buffer=buffers[view.buffer];
        const std::size_t element=components*size;
        const std::size_t stride=view.stride ? view.stride : element;
        if(stride<element || accessor.offset>view.length ||
           accessor.count>(view.length-accessor.offset+stride-1)/stride)
            return fail(error,"Accessor range or byte stride is invalid");
        const std::size_t start=view.offset+accessor.offset;
        if(start>buffer.size()) return fail(error,"Accessor starts outside its buffer");
        if(accessor.count>0) {
            const std::size_t last=start+(accessor.count-1)*stride+element;
            if(last>buffer.size()) return fail(error,"Accessor data extends beyond its buffer");
        }
        std::vector<float> result;
        result.reserve(accessor.count*components);
        for(std::size_t row=0;row<accessor.count;++row) {
            const std::uint8_t* item=buffer.data()+start+row*stride;
            for(std::size_t c=0;c<components;++c) {
                const float value=readComponent(item+c*size,accessor.componentType,accessor.normalized);
                if(!std::isfinite(value)) return fail(error,"Accessor contains a non-finite value");
                result.push_back(value);
            }
        }
        out=std::move(result);
        return true;
    }
};

Vec3 quaternionToEuler(float x,float y,float z,float w) {
    const float sinRoll=2.0f*(w*x+y*z);
    const float cosRoll=1.0f-2.0f*(x*x+y*y);
    const float sinPitch=2.0f*(w*y-z*x);
    const float sinYaw=2.0f*(w*z+x*y);
    const float cosYaw=1.0f-2.0f*(y*y+z*z);
    const float roll=std::atan2(sinRoll,cosRoll);
    const float pitch=std::asin(std::clamp(sinPitch,-1.0f,1.0f));
    const float yaw=std::atan2(sinYaw,cosYaw);
    return {degrees(roll),degrees(pitch),degrees(yaw)};
}

bool floatArray(const Json& value,std::size_t expected,std::vector<float>& out) {
    if(value.kind!=Json::Kind::Array || value.size()!=expected) return false;
    std::vector<float> result;
    result.reserve(expected);
    for(const Json& item:value.array) {
        if(item.kind!=Json::Kind::Number || !std::isfinite(item.number)) return false;
        result.push_back(static_cast<float>(item.number));
    }
    out=std::move(result);
    return true;
}

bool parseDocument(const std::string& jsonText,const std::string& basePath,
                   const std::vector<std::uint8_t>& embeddedBinary,
                   GltfAsset& destination,std::string* error) {
    Json root;
    JsonParser parser(jsonText);
    if(!parser.parse(root) || root.kind!=Json::Kind::Object)
        return fail(error,"glTF JSON is malformed");
    if(root.get("asset").get("version").asString()!="2.0")
        return fail(error,"Only glTF 2.0 assets are supported");

    Reader reader;
    const Json& buffers=root.get("buffers");
    for(std::size_t i=0;i<buffers.size();++i) {
        const Json& desc=buffers.at(i);
        const std::string uri=desc.get("uri").asString();
        std::vector<std::uint8_t> bytes;
        if(uri.empty()) {
            if(i!=0 || embeddedBinary.empty())
                return fail(error,"glTF buffer has no URI or embedded GLB binary data");
            bytes=embeddedBinary;
        } else if(uri.rfind("data:",0)==0) {
            if(!decodeDataUri(uri,bytes))
                return fail(error,"Unsupported glTF buffer data URI");
        } else {
            if(!readFile(basePath+uri,bytes))
                return fail(error,"Could not read glTF buffer URI: "+uri);
        }
        const std::uint32_t declared=numberU32(desc.get("byteLength"));
        if(bytes.size()<declared) return fail(error,"glTF buffer is shorter than byteLength");
        reader.buffers.push_back(std::move(bytes));
    }

    const Json& views=root.get("bufferViews");
    for(const Json& item:views.array) {
        BufferView view;
        view.buffer=numberU32(item.get("buffer"),UINT32_MAX);
        view.offset=numberU32(item.get("byteOffset"));
        view.length=numberU32(item.get("byteLength"));
        view.stride=numberU32(item.get("byteStride"));
        if(view.buffer>=reader.buffers.size() ||
           view.offset>reader.buffers[view.buffer].size() ||
           view.length>reader.buffers[view.buffer].size()-view.offset)
            return fail(error,"glTF bufferView exceeds its buffer");
        reader.views.push_back(view);
    }

    const Json& accessors=root.get("accessors");
    for(const Json& item:accessors.array) {
        if(item.get("sparse").kind!=Json::Kind::Null)
            return fail(error,"Sparse glTF accessors are not supported yet");
        Accessor accessor;
        accessor.view=item.get("bufferView").kind==Json::Kind::Number ?
            static_cast<std::int32_t>(item.get("bufferView").asNumber()) : -1;
        accessor.offset=numberU32(item.get("byteOffset"));
        accessor.count=numberU32(item.get("count"));
        accessor.componentType=numberU32(item.get("componentType"));
        accessor.normalized=item.get("normalized").boolean;
        accessor.type=item.get("type").asString();
        reader.accessors.push_back(std::move(accessor));
    }

    GltfAsset asset;
    const Json& images=root.get("images");
    for(const Json& imageDesc:images.array) {
        GltfImageSource image;
        image.uri=imageDesc.get("uri").asString();
        image.mimeType=imageDesc.get("mimeType").asString();
        if(!image.uri.empty() && image.uri.rfind("data:",0)==0) {
            if(!decodeDataUri(image.uri,image.encodedBytes,&image.mimeType))
                return fail(error,"Unsupported embedded glTF image data URI");
        } else if(image.uri.empty() && imageDesc.get("bufferView").kind==Json::Kind::Number) {
            const std::size_t viewIndex=numberU32(imageDesc.get("bufferView"),UINT32_MAX);
            if(viewIndex>=reader.views.size()) return fail(error,"Image bufferView index is invalid");
            const BufferView& view=reader.views[viewIndex];
            const auto& buffer=reader.buffers[view.buffer];
            image.encodedBytes.assign(buffer.begin()+static_cast<std::ptrdiff_t>(view.offset),
                                      buffer.begin()+static_cast<std::ptrdiff_t>(view.offset+view.length));
        } else if(!image.uri.empty()) {
            if(!readFile(basePath+image.uri,image.encodedBytes))
                return fail(error,"Could not read glTF image URI: "+image.uri);
        } else {
            return fail(error,"glTF image has neither URI nor bufferView");
        }
        asset.images.push_back(std::move(image));
    }

    std::vector<std::int32_t> textureSources;
    for(const Json& texture:root.get("textures").array) {
        textureSources.push_back(static_cast<std::int32_t>(
            texture.get("source").asNumber(-1)));
    }

    for(const Json& materialDesc:root.get("materials").array) {
        GltfMaterial material;
        const Json& pbr=materialDesc.get("pbrMetallicRoughness");
        std::vector<float> factor;
        if(pbr.get("baseColorFactor").kind!=Json::Kind::Null) {
            if(!floatArray(pbr.get("baseColorFactor"),4,factor))
                return fail(error,"Material baseColorFactor must contain four numbers");
            material.pbr.baseColor={factor[0],factor[1],factor[2]};
            material.pbr.alpha=factor[3];
        }
        material.pbr.metallic=static_cast<float>(pbr.get("metallicFactor").asNumber(1.0));
        material.pbr.roughness=static_cast<float>(pbr.get("roughnessFactor").asNumber(1.0));
        if(material.pbr.metallic<0 || material.pbr.metallic>1 ||
           material.pbr.roughness<0 || material.pbr.roughness>1)
            return fail(error,"PBR metallic and roughness factors must be in [0,1]");
        if(materialDesc.get("emissiveFactor").kind!=Json::Kind::Null) {
            if(!floatArray(materialDesc.get("emissiveFactor"),3,factor))
                return fail(error,"Material emissiveFactor must contain three numbers");
            material.pbr.emissive={factor[0],factor[1],factor[2]};
        }
        const auto imageForTexture=[&](const Json& info)->std::int32_t {
            if(info.kind!=Json::Kind::Object) return -1;
            const std::int32_t texture=static_cast<std::int32_t>(info.get("index").asNumber(-1));
            if(texture<0 || static_cast<std::size_t>(texture)>=textureSources.size()) return -2;
            const std::int32_t image=textureSources[static_cast<std::size_t>(texture)];
            return image>=0 && static_cast<std::size_t>(image)<asset.images.size() ? image : -2;
        };
        material.baseColorImage=imageForTexture(pbr.get("baseColorTexture"));
        material.metallicRoughnessImage=imageForTexture(pbr.get("metallicRoughnessTexture"));
        if(material.baseColorImage==-2 || material.metallicRoughnessImage==-2)
            return fail(error,"Material texture reference is invalid");
        asset.materials.push_back(std::move(material));
    }

    const Json& nodes=root.get("nodes");
    asset.nodes.resize(nodes.size());
    for(std::size_t i=0;i<nodes.size();++i) {
        const Json& source=nodes.at(i);
        GltfNode& node=asset.nodes[i];
        node.name=source.get("name").asString("Node_"+std::to_string(i));
        node.mesh=source.get("mesh").kind==Json::Kind::Number ?
            static_cast<std::int32_t>(source.get("mesh").asNumber()) : -1;
        node.skin=source.get("skin").kind==Json::Kind::Number ?
            static_cast<std::int32_t>(source.get("skin").asNumber()) : -1;
        std::vector<float> values;
        if(source.get("matrix").kind!=Json::Kind::Null)
            return fail(error,"Matrix-authored glTF nodes are not supported; use TRS nodes");
        if(source.get("translation").kind!=Json::Kind::Null) {
            if(!floatArray(source.get("translation"),3,values))
                return fail(error,"Node translation must contain three numbers");
            node.translation={values[0],values[1],values[2]};
        }
        if(source.get("rotation").kind!=Json::Kind::Null) {
            if(!floatArray(source.get("rotation"),4,values))
                return fail(error,"Node rotation must contain four quaternion values");
            node.rotation=quaternionToEuler(values[0],values[1],values[2],values[3]);
        }
        if(source.get("scale").kind!=Json::Kind::Null) {
            if(!floatArray(source.get("scale"),3,values))
                return fail(error,"Node scale must contain three numbers");
            node.scale={values[0],values[1],values[2]};
        }
        if(node.mesh>=0 && static_cast<std::size_t>(node.mesh)>=root.get("meshes").size())
            return fail(error,"Node references an invalid mesh");
        if(node.skin>=0 && static_cast<std::size_t>(node.skin)>=root.get("skins").size())
            return fail(error,"Node references an invalid skin");
        for(const Json& child:source.get("children").array) {
            const std::size_t childIndex=numberU32(child,UINT32_MAX);
            if(childIndex>=asset.nodes.size() || childIndex==i ||
               asset.nodes[childIndex].parent!=-1)
                return fail(error,"Node hierarchy contains an invalid or repeated child");
            asset.nodes[childIndex].parent=static_cast<std::int32_t>(i);
        }
    }
    asset.skeleton.bones.reserve(asset.nodes.size());
    for(const GltfNode& node:asset.nodes) {
        asset.skeleton.bones.push_back({node.name,node.parent,node.translation,
            node.rotation,node.scale,Mat4::identity()});
    }

    for(const Json& skin:root.get("skins").array) {
        const Json& joints=skin.get("joints");
        if(joints.kind!=Json::Kind::Array || joints.size()==0 || joints.size()>65535)
            return fail(error,"A glTF skin must contain between 1 and 65535 joints");
        GltfSkin parsedSkin;
        parsedSkin.name=skin.get("name").asString("Skin");
        parsedSkin.inverseBindMatrices.assign(joints.size(),Mat4::identity());
        std::vector<unsigned char> seen(asset.nodes.size(),0);
        for(std::size_t j=0;j<joints.size();++j) {
            const std::size_t nodeIndex=numberU32(joints.at(j),UINT32_MAX);
            if(nodeIndex>=asset.nodes.size() || seen[nodeIndex])
                return fail(error,"Skin joints contain an invalid or duplicate node");
            seen[nodeIndex]=1;
            parsedSkin.jointNodeIndices.push_back(static_cast<std::uint32_t>(nodeIndex));
        }
        const Json& inverseAccessor=skin.get("inverseBindMatrices");
        if(inverseAccessor.kind==Json::Kind::Number) {
            std::vector<float> inverseValues;
            std::size_t components=0;
            if(!reader.floats(static_cast<std::int32_t>(inverseAccessor.asNumber()),
                              inverseValues,components,error)) return false;
            if(components!=16 || inverseValues.size()!=joints.size()*16)
                return fail(error,"Skin inverseBindMatrices must be one MAT4 per joint");
            for(std::size_t j=0;j<joints.size();++j)
                for(std::size_t k=0;k<16;++k)
                    parsedSkin.inverseBindMatrices[j].data[k]=inverseValues[j*16+k];
        }
        asset.skins.push_back(std::move(parsedSkin));
    }

    for(std::size_t meshIndex=0;meshIndex<root.get("meshes").size();++meshIndex) {
        const Json& meshDesc=root.get("meshes").at(meshIndex);
        for(const Json& primitiveDesc:meshDesc.get("primitives").array) {
            const Json& attributes=primitiveDesc.get("attributes");
            const Json& positionAccessor=attributes.get("POSITION");
            if(positionAccessor.kind!=Json::Kind::Number)
                return fail(error,"Every glTF triangle primitive requires POSITION");
            std::vector<float> positions,normals,uvs;
            std::size_t positionComponents=0,normalComponents=0,uvComponents=0;
            if(!reader.floats(static_cast<std::int32_t>(positionAccessor.asNumber()),
                              positions,positionComponents,error)) return false;
            if(positionComponents!=3 || positions.size()/3>65535)
                return fail(error,"glTF POSITION must be VEC3 and fit a 16-bit mesh");
            const std::size_t vertexCount=positions.size()/3;
            const Json& normalAccessor=attributes.get("NORMAL");
            const Json& uvAccessor=attributes.get("TEXCOORD_0");
            if(normalAccessor.kind==Json::Kind::Number) {
                if(!reader.floats(static_cast<std::int32_t>(normalAccessor.asNumber()),
                                  normals,normalComponents,error)) return false;
                if(normalComponents!=3 || normals.size()!=vertexCount*3)
                    return fail(error,"glTF NORMAL count does not match POSITION");
            }
            if(uvAccessor.kind==Json::Kind::Number) {
                if(!reader.floats(static_cast<std::int32_t>(uvAccessor.asNumber()),
                                  uvs,uvComponents,error)) return false;
                if(uvComponents!=2 || uvs.size()!=vertexCount*2)
                    return fail(error,"glTF TEXCOORD_0 count does not match POSITION");
            }
            GltfPrimitive primitive;
            primitive.sourceMeshIndex=static_cast<std::uint32_t>(meshIndex);
            primitive.materialIndex=primitiveDesc.get("material").kind==Json::Kind::Number ?
                static_cast<std::int32_t>(primitiveDesc.get("material").asNumber()) : -1;
            if(primitive.materialIndex>=0 &&
               static_cast<std::size_t>(primitive.materialIndex)>=asset.materials.size())
                return fail(error,"Primitive references an invalid material");
            primitive.mesh.vertices.resize(vertexCount);
            for(std::size_t v=0;v<vertexCount;++v) {
                MeshVertex& vertex=primitive.mesh.vertices[v];
                vertex.position={positions[v*3],positions[v*3+1],positions[v*3+2]};
                if(!normals.empty())
                    vertex.normal=normalized(Vec3{normals[v*3],normals[v*3+1],normals[v*3+2]});
                if(!uvs.empty()) vertex.uv={uvs[v*2],uvs[v*2+1]};
            }

            std::vector<std::uint32_t> sourceIndices;
            const Json& indicesAccessor=primitiveDesc.get("indices");
            if(indicesAccessor.kind==Json::Kind::Number) {
                std::vector<float> raw;
                std::size_t indexComponents=0;
                if(!reader.floats(static_cast<std::int32_t>(indicesAccessor.asNumber()),
                                  raw,indexComponents,error)) return false;
                if(indexComponents!=1) return fail(error,"glTF indices accessor must be SCALAR");
                sourceIndices.reserve(raw.size());
                for(float value:raw) {
                    if(value<0.0f || value>=static_cast<float>(vertexCount) ||
                       std::floor(value)!=value)
                        return fail(error,"glTF index references an invalid vertex");
                    sourceIndices.push_back(static_cast<std::uint32_t>(value));
                }
            } else {
                sourceIndices.resize(vertexCount);
                for(std::size_t i=0;i<vertexCount;++i) sourceIndices[i]=static_cast<std::uint32_t>(i);
            }
            const std::uint32_t mode=numberU32(primitiveDesc.get("mode"),4);
            std::vector<std::uint32_t> triangles;
            if(mode==4) {
                if(sourceIndices.size()%3!=0)
                    return fail(error,"glTF triangle list index count is not divisible by three");
                triangles=sourceIndices;
            } else if(mode==5) {
                for(std::size_t i=2;i<sourceIndices.size();++i) {
                    if(i%2==0) triangles.insert(triangles.end(),
                        {sourceIndices[i-2],sourceIndices[i-1],sourceIndices[i]});
                    else triangles.insert(triangles.end(),
                        {sourceIndices[i-1],sourceIndices[i-2],sourceIndices[i]});
                }
            } else if(mode==6) {
                for(std::size_t i=2;i<sourceIndices.size();++i)
                    triangles.insert(triangles.end(),{sourceIndices[0],sourceIndices[i-1],sourceIndices[i]});
            } else {
                return fail(error,"Only glTF triangle list, strip and fan primitives are supported");
            }
            if(triangles.empty() || triangles.size()%3!=0)
                return fail(error,"glTF primitive does not contain triangles");
            primitive.mesh.indices.reserve(triangles.size());
            for(std::uint32_t index:triangles)
                primitive.mesh.indices.push_back(static_cast<std::uint16_t>(index));

            const Json& jointsAccessor=attributes.get("JOINTS_0");
            const Json& weightsAccessor=attributes.get("WEIGHTS_0");
            if((jointsAccessor.kind==Json::Kind::Number)!=(weightsAccessor.kind==Json::Kind::Number))
                return fail(error,"JOINTS_0 and WEIGHTS_0 must be supplied together");
            if(jointsAccessor.kind==Json::Kind::Number) {
                std::vector<float> jointValues,weightValues;
                std::size_t jointComponents=0,weightComponents=0;
                if(!reader.floats(static_cast<std::int32_t>(jointsAccessor.asNumber()),
                                  jointValues,jointComponents,error) ||
                   !reader.floats(static_cast<std::int32_t>(weightsAccessor.asNumber()),
                                  weightValues,weightComponents,error)) return false;
                if(jointComponents!=4 || weightComponents!=4 ||
                   jointValues.size()!=vertexCount*4 || weightValues.size()!=vertexCount*4)
                    return fail(error,"Skin vertex attributes must both be VEC4");
                primitive.skin.resize(vertexCount);
                for(std::size_t v=0;v<vertexCount;++v) for(std::size_t c=0;c<4;++c) {
                    const float joint=jointValues[v*4+c];
                    if(joint<0 || joint>=65536 || std::floor(joint)!=joint)
                        return fail(error,"Skin joint index is invalid");
                    primitive.skin[v].joints[c]=static_cast<std::uint16_t>(joint);
                    primitive.skin[v].weights[c]=weightValues[v*4+c];
                    if(primitive.skin[v].weights[c]<0.0f)
                        return fail(error,"Skin weight must not be negative");
                }
            }

            for(const Json& targetDesc:primitiveDesc.get("targets").array) {
                MorphTarget target;
                std::vector<float> delta;
                std::size_t comps=0;
                const Json& p=targetDesc.get("POSITION");
                if(p.kind==Json::Kind::Number) {
                    if(!reader.floats(static_cast<std::int32_t>(p.asNumber()),delta,comps,error)) return false;
                    if(comps!=3 || delta.size()!=vertexCount*3)
                        return fail(error,"Morph POSITION delta count is invalid");
                    target.positionDeltas.resize(vertexCount);
                    for(std::size_t v=0;v<vertexCount;++v)
                        target.positionDeltas[v]={delta[v*3],delta[v*3+1],delta[v*3+2]};
                }
                const Json& n=targetDesc.get("NORMAL");
                if(n.kind==Json::Kind::Number) {
                    if(!reader.floats(static_cast<std::int32_t>(n.asNumber()),delta,comps,error)) return false;
                    if(comps!=3 || delta.size()!=vertexCount*3)
                        return fail(error,"Morph NORMAL delta count is invalid");
                    target.normalDeltas.resize(vertexCount);
                    for(std::size_t v=0;v<vertexCount;++v)
                        target.normalDeltas[v]={delta[v*3],delta[v*3+1],delta[v*3+2]};
                }
                primitive.morphTargets.push_back(std::move(target));
            }

            if(normals.empty()) {
                std::vector<Vec3> accumulated(vertexCount,Vec3{});
                const auto& indices=primitive.mesh.indices;
                for(std::size_t i=0;i+2<indices.size();i+=3) {
                    const auto a=indices[i],b=indices[i+1],c=indices[i+2];
                    const Vec3 face=normalized(cross(
                        primitive.mesh.vertices[b].position-primitive.mesh.vertices[a].position,
                        primitive.mesh.vertices[c].position-primitive.mesh.vertices[a].position));
                    accumulated[a]+=face; accumulated[b]+=face; accumulated[c]+=face;
                }
                for(std::size_t v=0;v<vertexCount;++v)
                    primitive.mesh.vertices[v].normal=normalized(accumulated[v]);
            }
            asset.primitives.push_back(std::move(primitive));
        }
    }

    for(const Json& animationDesc:root.get("animations").array) {
        AnimationClip clip;
        clip.name=animationDesc.get("name").asString("Animation");
        const Json& samplers=animationDesc.get("samplers");
        for(const Json& channel:animationDesc.get("channels").array) {
            const std::size_t samplerIndex=numberU32(channel.get("sampler"),UINT32_MAX);
            const Json& target=channel.get("target");
            const std::size_t nodeIndex=numberU32(target.get("node"),UINT32_MAX);
            if(samplerIndex>=samplers.size() || nodeIndex>=asset.nodes.size())
                return fail(error,"Animation channel references an invalid sampler or node");
            const std::string path=target.get("path").asString();
            AnimationPath animationPath;
            std::size_t outputComponents=3;
            if(path=="translation") animationPath=AnimationPath::Translation;
            else if(path=="rotation") { animationPath=AnimationPath::Rotation; outputComponents=4; }
            else if(path=="scale") animationPath=AnimationPath::Scale;
            else if(path=="weights") continue;
            else return fail(error,"Unsupported glTF animation target path");
            const Json& sampler=samplers.at(samplerIndex);
            const std::string interpolation=sampler.get("interpolation").asString("LINEAR");
            if(interpolation=="CUBICSPLINE")
                return fail(error,"CUBICSPLINE animation interpolation is not supported yet");
            if(interpolation!="LINEAR" && interpolation!="STEP")
                return fail(error,"Unknown glTF animation interpolation mode");
            std::vector<float> times,values;
            std::size_t timeComponents=0,valueComponents=0;
            if(!reader.floats(static_cast<std::int32_t>(sampler.get("input").asNumber(-1)),
                              times,timeComponents,error) ||
               !reader.floats(static_cast<std::int32_t>(sampler.get("output").asNumber(-1)),
                              values,valueComponents,error)) return false;
            if(timeComponents!=1 || valueComponents!=outputComponents ||
               values.size()!=times.size()*outputComponents)
                return fail(error,"Animation input/output accessor dimensions do not match");
            AnimationTrack track;
            track.bone=nodeIndex;
            track.path=animationPath;
            track.step=interpolation=="STEP";
            for(std::size_t i=0;i<times.size();++i) {
                if(times[i]<0.0f || (i>0 && times[i]<times[i-1]))
                    return fail(error,"Animation key times must be sorted and non-negative");
                Vec3 value;
                if(outputComponents==4)
                    value=quaternionToEuler(values[i*4],values[i*4+1],
                                            values[i*4+2],values[i*4+3]);
                else value={values[i*3],values[i*3+1],values[i*3+2]};
                track.keys.push_back({times[i],value});
                clip.duration=std::max(clip.duration,times[i]);
            }
            if(!track.keys.empty()) clip.tracks.push_back(std::move(track));
        }
        asset.animations.push_back(std::move(clip));
    }

    if(!asset.skeleton.valid(error)) return false;
    destination=std::move(asset);
    if(error) error->clear();
    return true;
}

} // namespace

bool GltfAsset::buildSkinPalette(std::size_t skinIndex,
                                 std::vector<Mat4>& palette,
                                 std::string* error) const {
    if(skinIndex>=skins.size()) return fail(error,"Skin index is out of range");
    std::vector<Mat4> nodePalette;
    if(!skeleton.buildPalette(nodePalette,error)) return false;
    const GltfSkin& skin=skins[skinIndex];
    if(skin.jointNodeIndices.size()!=skin.inverseBindMatrices.size())
        return fail(error,"Skin joint and inverse-bind counts do not match");
    std::vector<Mat4> result;
    result.reserve(skin.jointNodeIndices.size());
    for(std::size_t i=0;i<skin.jointNodeIndices.size();++i) {
        const std::uint32_t node=skin.jointNodeIndices[i];
        if(node>=nodePalette.size()) return fail(error,"Skin references a missing node transform");
        result.push_back(nodePalette[node]*skin.inverseBindMatrices[i]);
    }
    palette=std::move(result);
    if(error) error->clear();
    return true;
}

bool GltfImporter::loadGlbBytes(const std::vector<std::uint8_t>& bytes,
                                GltfAsset& destination,std::string* error) {
    GlbDocument document;
    if(!GlbDocument::parse(bytes,document,error)) return false;
    return parseDocument(document.json,{},document.binary,destination,error);
}

bool GltfImporter::loadFile(const std::string& path,GltfAsset& destination,
                            std::string* error) {
    std::vector<std::uint8_t> bytes;
    if(!readFile(path,bytes)) return fail(error,"Could not read glTF asset: "+path);
    if(bytes.size()>=4 && bytes[0]=='g' && bytes[1]=='l' && bytes[2]=='T' && bytes[3]=='F')
        return loadGlbBytes(bytes,destination,error);
    const std::string json(reinterpret_cast<const char*>(bytes.data()),bytes.size());
    return parseDocument(json,directoryOf(path),{},destination,error);
}

} // namespace meshy
