#include "WindowTransitions.h"
#include "RecoveredAnimation.h"
#include "gui.h"
#include "imgui_internal.h"
#include <map>
#include <vector>
namespace {
struct Entry {float alpha=0,snapshotAlpha=1,menuAlpha=1;bool active=false;std::vector<ImDrawList*> lists;};
std::map<ImGuiID,Entry> entries;
std::vector<ImDrawList*> closing;
float lastScale=0;ImVec2 lastDisplay;
ImTextureData* atlas=nullptr;int atlasWidth=0,atlasHeight=0;
bool AtlasChanged(){auto* current=ImGui::GetIO().Fonts->TexData;return current!=atlas||(current&&(current->Width!=atlasWidth||current->Height!=atlasHeight));}
void TrackAtlas(){atlas=ImGui::GetIO().Fonts->TexData;atlasWidth=atlas?atlas->Width:0;atlasHeight=atlas?atlas->Height:0;}
void Delete(std::vector<ImDrawList*>& lists){for(auto* d:lists)IM_DELETE(d);lists.clear();}
void Move(ImDrawList* list,float dy){for(auto& v:list->VtxBuffer)v.pos.y+=dy;for(auto& cmd:list->CmdBuffer){cmd.ClipRect.y+=dy;cmd.ClipRect.w+=dy;}}
void Alpha(ImDrawList* list,float factor){for(auto& v:list->VtxBuffer){unsigned a=(v.col>>IM_COL32_A_SHIFT)&255;v.col=(v.col&~IM_COL32_A_MASK)|(ImU32(ImClamp(int(a*factor),0,255))<<IM_COL32_A_SHIFT);}}
}
namespace window_transitions {
void Clear(){Delete(closing);for(auto& [id,e]:entries)Delete(e.lists);entries.clear();}
void Update(){
 Delete(closing);auto& g=*GImGui;float scale=gui::MenuScale();auto display=g.IO.DisplaySize;
 if(scale!=lastScale||display.x!=lastDisplay.x||display.y!=lastDisplay.y||AtlasChanged())Clear();lastScale=scale;lastDisplay=display;TrackAtlas();
 for(auto& [id,e]:entries)e.active=false;
 std::vector<std::pair<ImGuiWindow*,ImGuiID>> windows;
 for(auto* w:g.Windows){
  if(w->LastFrameActive!=g.FrameCount||w->Hidden||w->DrawList->VtxBuffer.empty())continue;
  auto* root=w;while(root&&!(root->Flags&ImGuiWindowFlags_Popup))root=root->ParentWindow;
  if(!root)continue;
  bool callback=false;for(auto& cmd:w->DrawList->CmdBuffer)callback|=cmd.UserCallback!=nullptr;if(callback)continue;
  entries[root->ID].active=true;windows.emplace_back(w,root->ID);
 }
 for(auto& [id,e]:entries){e.alpha=recovered_animation::Approach(e.alpha,e.active,20,g.IO.DeltaTime,gui::AnimationSpeed());if(e.active){Delete(e.lists);e.snapshotAlpha=e.alpha;e.menuAlpha=gui::MenuOpacity();}}
 for(auto [window,id]:windows){auto& e=entries[id];Move(window->DrawList,(1-e.alpha)*5*scale);Alpha(window->DrawList,e.alpha);e.lists.push_back(window->DrawList->CloneOutput());}
 for(auto it=entries.begin();it!=entries.end();){auto& e=it->second;
  if(!e.active){
   if(e.alpha<=0||gui::MenuOpacity()<=0){Delete(e.lists);it=entries.erase(it);continue;}
   float factor=e.alpha/ImMax(.001f,e.snapshotAlpha)*gui::MenuOpacity()/ImMax(.001f,e.menuAlpha);
   for(auto* list:e.lists){auto* copy=list->CloneOutput();Move(copy,(e.snapshotAlpha-e.alpha)*5*scale);Alpha(copy,factor);closing.push_back(copy);}
  }++it;
 }
}
void AppendClosing(ImDrawData* data){if(AtlasChanged()){Clear();TrackAtlas();return;}for(auto* list:closing){list->_VtxWritePtr=list->VtxBuffer.Data+list->VtxBuffer.Size;list->_IdxWritePtr=list->IdxBuffer.Data+list->IdxBuffer.Size;list->_VtxCurrentIdx=list->VtxBuffer.Size;data->AddDrawList(list);}}
float Opacity(ImGuiID popup){auto i=entries.find(popup);return i==entries.end()?0:i->second.alpha;}
int ClosingCount(){return int(closing.size());}
}
