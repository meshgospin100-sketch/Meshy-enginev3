#include "Editor/Editor.h"
#include <cassert>
int main(){meshy::Scene s;meshy::Editor e(s);auto& o=e.createObject("Mover");assert(e.select(&o));e.translateSelected({1,2,3});auto p=o.transform().position;assert(p.x==1&&p.y==2&&p.z==3);}
