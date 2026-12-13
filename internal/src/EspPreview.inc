// Embedded Chaos geometry and authored idle poses, independent of the current match.
struct ChaosPreviewData {
 unsigned vertices=0,frames=0;float duration=0;
 std::vector<ImVec2> uv;std::vector<unsigned> indices;std::vector<RobotVertex> poses;bool valid=false;
};
const ChaosPreviewData& ChaosPreview(){
 static const auto model=[](){ChaosPreviewData m;auto blob=resources::Get(112);
  if(!blob.data||blob.size<20||memcmp(blob.data,"IHC1",4))return m;
  unsigned count=0;auto bytes=static_cast<const unsigned char*>(blob.data);
  memcpy(&m.vertices,bytes+4,4);memcpy(&count,bytes+8,4);memcpy(&m.frames,bytes+12,4);memcpy(&m.duration,bytes+16,4);
  size_t uvBytes=size_t(m.vertices)*8,indexBytes=size_t(count)*4,poseBytes=size_t(m.vertices)*m.frames*sizeof(RobotVertex);
  if(!m.vertices||m.vertices>100000||!m.frames||m.frames>256||count>600000||count%3||!std::isfinite(m.duration)||m.duration<=0||20+uvBytes+indexBytes+poseBytes!=blob.size)return m;
  m.uv.resize(m.vertices);m.indices.resize(count);m.poses.resize(size_t(m.vertices)*m.frames);
  memcpy(m.uv.data(),bytes+20,uvBytes);memcpy(m.indices.data(),bytes+20+uvBytes,indexBytes);memcpy(m.poses.data(),bytes+20+uvBytes+indexBytes,poseBytes);
  for(auto index:m.indices)if(index>=m.vertices)return ChaosPreviewData{};
  for(auto& v:m.poses)if(!std::isfinite(v.position.x)||!std::isfinite(v.position.y)||!std::isfinite(v.position.z))return ChaosPreviewData{};
  m.valid=true;return m;}();return model;
}
RobotVertex SampleChaosPose(const ChaosPreviewData& model,unsigned vertex,double time){
 double cycle=fmod(time,double(model.duration));if(cycle<0)cycle+=model.duration;
 float phase=float(cycle/model.duration*model.frames);unsigned frame=unsigned(phase)%model.frames,next=(frame+1)%model.frames;float mix=phase-floorf(phase);
 auto& a=model.poses[size_t(frame)*model.vertices+vertex];auto& b=model.poses[size_t(next)*model.vertices+vertex];
 return {{a.position.x+(b.position.x-a.position.x)*mix,a.position.y+(b.position.y-a.position.y)*mix,a.position.z+(b.position.z-a.position.z)*mix},
         {a.normal.x+(b.normal.x-a.normal.x)*mix,a.normal.y+(b.normal.y-a.normal.y)*mix,a.normal.z+(b.normal.z-a.normal.z)*mix}};
}
int TestEspPreview(std::ostream& log){
 const auto& m=ChaosPreview();if(!m.valid){log<<"FAIL Chaos preview geometry validates\n";return 1;}
 log<<"PASS Chaos preview indices, finite positions and buffer sizes validate\n";
 unsigned probe=0;float biggest=0;
 for(unsigned i=0;i<m.vertices;++i){auto a=SampleChaosPose(m,i,0).position,b=SampleChaosPose(m,i,1).position;float difference=fabsf(a.x-b.x)+fabsf(a.y-b.y)+fabsf(a.z-b.z);if(difference>biggest){biggest=difference;probe=i;}}
 int changes=0;auto previous=SampleChaosPose(m,probe,0).position;
 for(int frame=1;frame<=144;++frame){auto p=SampleChaosPose(m,probe,double(frame)/144).position;if(fabsf(p.x-previous.x)+fabsf(p.y-previous.y)+fabsf(p.z-previous.z)>1e-8f)++changes;previous=p;}
 bool smooth=changes>135;log<<(smooth?"PASS ":"FAIL ")<<"Chaos animation interpolates at 144 Hz instead of stepping baked poses\n";
 auto a=SampleChaosPose(m,probe,m.duration-.0001).position,b=SampleChaosPose(m,probe,.0001).position;
 bool seamless=fabsf(a.x-b.x)+fabsf(a.y-b.y)+fabsf(a.z-b.z)<.001f;log<<(seamless?"PASS ":"FAIL ")<<"Chaos idle loop has no visible seam\n";
 return !smooth+!seamless;
}
void DrawEspPreview(ImDrawList* dl,ImVec2 pos,ImVec2 size,const Options& o,float yaw){
 float scale=size.y*.68f/1.8f,cx=pos.x+size.x*.5f,feet=pos.y+size.y*.82f;
 float top=feet-size.y*.68f,bottom=feet,w=(bottom-top)*.43f*o.boxWidth*.01f,left=cx-w*.5f,right=cx+w*.5f;
 const auto& model=ChaosPreview();const auto* image=resources::ItemIcon(100);
 if(model.valid&&image&&image->texture){
  struct Vertex{ImVec2 p;float z,light;};struct Face{unsigned a,b,c;float z;};
  static std::vector<Vertex> vertices;static std::vector<Face> faces;
  vertices.resize(model.vertices);faces.resize(model.indices.size()/3);
  float angle=yaw*.01745329252f,cosine=cosf(angle),sine=sinf(angle);
  for(unsigned i=0;i<model.vertices;++i){auto v=SampleChaosPose(model,i,ImGui::GetTime());auto p=v.position,n=v.normal;
   float x=p.x*cosine+p.z*sine,z=-p.x*sine+p.z*cosine;
   vertices[i]={{cx+x*scale,feet-p.y*scale},z,std::clamp(.85f+(-n.x*sine+n.z*cosine)*.2f+n.y*.12f,.58f,1.f)};
  }
  for(size_t i=0;i<faces.size();++i){unsigned a=model.indices[i*3],b=model.indices[i*3+1],c=model.indices[i*3+2];faces[i]={a,b,c,vertices[a].z+vertices[b].z+vertices[c].z};}
  std::sort(faces.begin(),faces.end(),[](const Face& a,const Face& b){return a.z>b.z;});
  dl->PushTextureID(ImTextureID(image->texture));
  // Batches keep the 16-bit vertex index range valid; no per-triangle draw calls.
  for(size_t start=0;start<faces.size();start+=10000){size_t end=std::min(start+10000,faces.size());dl->PrimReserve(int((end-start)*3),int((end-start)*3));
   for(size_t i=start;i<end;++i){auto& face=faces[i];float light=(vertices[face.a].light+vertices[face.b].light+vertices[face.c].light)/3;ImVec4 color{light,light,light,1};
    if(o.chamsPlayers){color=ChamsTone(o,o.chamsHidden&&(vertices[face.a].p.x+vertices[face.b].p.x+vertices[face.c].p.x)/3<cx-15?1:0,float(ImGui::GetTime()));color.x*=light;color.y*=light;color.z*=light;}
    auto tint=ImGui::ColorConvertFloat4ToU32(color);unsigned index=dl->_VtxCurrentIdx;
    dl->PrimWriteIdx(ImDrawIdx(index));dl->PrimWriteIdx(ImDrawIdx(index+1));dl->PrimWriteIdx(ImDrawIdx(index+2));
    for(auto v:{face.a,face.b,face.c})dl->PrimWriteVtx(vertices[v].p,model.uv[v],tint);
   }
  }dl->PopTextureID();
 }else dl->AddText({pos.x+12,pos.y+size.y*.4f},IM_COL32(155,170,190,255),"Chaos preview resource unavailable");
    auto tint=Tint("ChaosRifleman",o);float textSize=float(o.textSize);
    if(o.enabled&&o.boxes){
        if(o.boxStyle==0){dl->AddRect({left,top},{right,bottom},IM_COL32(0,0,0,220),0,0,3);dl->AddRect({left,top},{right,bottom},tint);}
        else for(int x=0;x<2;++x)for(int y=0;y<2;++y){ImVec2 point{x?right:left,y?bottom:top};float length=w*.25f;dl->AddLine(point,{point.x+(x?-length:length),point.y},tint);dl->AddLine(point,{point.x,point.y+(y?-length:length)},tint);}
    }
    if(o.enabled&&o.skeleton){
        const ImVec2 joints[]={{0,.9f},{0,1.3f},{0,1.63f},{-.21f,1.42f},{.21f,1.42f},{-.29f,1.16f},{.29f,1.16f},{-.29f,.91f},{.29f,.91f},{-.12f,.49f},{.12f,.49f},{-.12f,.07f},{.12f,.07f}};
        const int links[][2]={{0,1},{1,2},{1,3},{1,4},{3,5},{4,6},{5,7},{6,8},{0,9},{0,10},{9,11},{10,12}};
        for(auto& link:links){auto a=joints[link[0]],b=joints[link[1]];dl->AddLine({cx+a.x*cosf(yaw*.01745329252f)*scale,feet-a.y*scale},{cx+b.x*cosf(yaw*.01745329252f)*scale,feet-b.y*scale},tint,float(o.thickness));}
    }
    if(o.enabled&&o.healthBar){float x=o.healthSide?right+4:left-7;dl->AddRectFilled({x,top},{x+4,bottom},IM_COL32(0,0,0,220));dl->AddRectFilled({x+1,top+(bottom-top)*.18f},{x+3,bottom-1},IM_COL32(75,220,110,255));}
    if(o.enabled&&o.names)Label(dl,PlayerLabelPosition(o.nameAnchor,"INHOOK",left,top,right,bottom,textSize),"INHOOK",tint,textSize,o.labelBackground);
    std::string info=o.roles?"Chaos Rifleman":"";if(o.distance){if(!info.empty())info+="  ";info+="25 m";}if(o.health){if(!info.empty())info+="  ";info+="82/100 HP";}
    if(o.enabled&&!info.empty()){auto at=PlayerLabelPosition(o.infoAnchor,info,left,top,right,bottom,textSize);if(o.names&&o.nameAnchor==o.infoAnchor)at.y+=(o.infoAnchor==0?-1:1)*(textSize+3);Label(dl,at,info,tint,textSize,o.labelBackground);}
}
