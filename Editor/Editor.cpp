#include "Editor/Editor.h"
namespace meshy {
GameObject& Editor::createObject(const std::string& name) { return scene_.createObject(name); }
bool Editor::select(GameObject* object) {
 if (!object) { selected_=nullptr; return true; }
 for (const auto& candidate:scene_.objects()) if(candidate.get()==object){selected_=object;return true;}
 return false;
}
void Editor::translateSelected(Vec3 d) {
 if(!selected_) return; auto& p=selected_->transform().position; p.x+=d.x;p.y+=d.y;p.z+=d.z;
}
}
