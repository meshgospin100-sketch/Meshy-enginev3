#include "Engine/Scene/Scene.h"
#include <cassert>
int main(){meshy::Scene s;auto& o=s.createObject("Cube");assert(o.name()=="Cube");assert(s.objects().size()==1);assert(s.removeObject(&o));assert(s.objects().empty());}
