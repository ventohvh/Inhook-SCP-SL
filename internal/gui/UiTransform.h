#pragma once
#include "imgui.h"
#include <algorithm>
namespace ui_transform {
struct Space {
 float scale=1,alpha=1;
 const ImVec2* origin=nullptr;
 ImVec2 Map(ImVec2 p) const {const ImVec2 o=origin?*origin:ImVec2();return ImVec2(o.x+(p.x-o.x)*scale,o.y+(p.y-o.y)*scale);}
 ImVec2 Size(ImVec2 p) const {return ImVec2(p.x*scale,p.y*scale);}
 ImU32 Color(ImU32 c) const {return (c&~IM_COL32_A_MASK)|ImU32(int(((c>>IM_COL32_A_SHIFT)&255)*std::clamp(alpha,0.f,1.f)))<<IM_COL32_A_SHIFT;}
};
// Transform vector geometry before tessellation; fonts are baked at the actual pixel size.
struct DrawList {
 ImDrawList* raw=nullptr;Space* space=nullptr;
 ImVec2 P(ImVec2 p) const{return space->Map(p);}float S(float n) const{return n*space->scale;}ImU32 C(ImU32 c) const{return space->Color(c);}
 void AddText(ImFont* font,float size,ImVec2 p,ImU32 color,const char* text){raw->AddText(font,S(size),P(p),C(color),text);}
 void AddRectFilled(ImVec2 a,ImVec2 b,ImU32 c,float rounding=0,ImDrawFlags flags=0){raw->AddRectFilled(P(a),P(b),C(c),S(rounding),flags);}
 void AddRect(ImVec2 a,ImVec2 b,ImU32 c,float rounding=0,ImDrawFlags flags=0,float thickness=1){raw->AddRect(P(a),P(b),C(c),S(rounding),flags,S(thickness));}
 void AddLine(ImVec2 a,ImVec2 b,ImU32 c,float thickness=1){raw->AddLine(P(a),P(b),C(c),S(thickness));}
 void AddCircleFilled(ImVec2 p,float radius,ImU32 c,int segments=0){raw->AddCircleFilled(P(p),S(radius),C(c),segments);}
 void AddCircle(ImVec2 p,float radius,ImU32 c,int segments=0,float thickness=1){raw->AddCircle(P(p),S(radius),C(c),segments,S(thickness));}
 void PushClipRect(ImVec2 a,ImVec2 b,bool intersect=false){raw->PushClipRect(P(a),P(b),intersect);}
 void PopClipRect(){raw->PopClipRect();}
 void AddImageRounded(ImTextureRef texture,ImVec2 a,ImVec2 b,ImVec2 uv0,ImVec2 uv1,ImU32 c,float rounding){raw->AddImageRounded(texture,P(a),P(b),uv0,uv1,C(c),S(rounding));}
 void AddRectFilledMultiColor(ImVec2 a,ImVec2 b,ImU32 c0,ImU32 c1,ImU32 c2,ImU32 c3){raw->AddRectFilledMultiColor(P(a),P(b),C(c0),C(c1),C(c2),C(c3));}
};
}
