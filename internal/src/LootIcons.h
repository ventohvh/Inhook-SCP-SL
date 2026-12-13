#pragma once
#include "imgui.h"
#include <cmath>
namespace inhook_visual {
inline void LootIcon(ImDrawList* dl,ImVec2 center,float size,int item,ImU32 color){
    auto p=[&](float x,float y){return ImVec2(center.x+(x-50)*size*.02f,center.y+(y-25)*size*.02f);};
    auto line=[&](float x,float y,float a,float b){dl->AddLine(p(x,y),p(a,b),color,size*.065f);};
    auto rect=[&](float x,float y,float a,float b,bool fill=true){if(fill)dl->AddRectFilled(p(x,y),p(a,b),color,size*.06f);else dl->AddRect(p(x,y),p(a,b),color,size*.06f,0,size*.065f);};
    auto poly=[&](const ImVec2* points,int count){ImVec2 converted[20];for(int i=0;i<count;++i)converted[i]=p(points[i].x,points[i].y);dl->AddConvexPolyFilled(converted,count,color);};
    bool card=(item>=0&&item<=11)||(item>=63&&item<=66)||item==61;
    bool ammo=item==19||item==22||item==27||item==28||item==29;
    bool medical=item==14||item==33||item==34;
    bool gun=item==13||item==20||item==21||item==23||item==24||item==30||item==39||item==40||item==41||item==47||item==48||item==52||item==53||item==62||item==16;
    if(card){rect(20,8,80,42,false);rect(27,19,40,31);line(47,20,73,20);line(47,27,73,27);line(27,36,64,36);}
    else if(gun){
        bool pistol=item==13||item==30||item==39||item==48;
        if(pistol){rect(25,11,77,21);rect(30,21,54,27);ImVec2 grip[]={{34,23},{49,25},{44,44},{29,41}};poly(grip,4);line(52,23,60,30);line(60,30,48,30);if(item==39)dl->AddCircleFilled(p(51,22),size*.13f,color,10);}
        else{rect(24,18,72,29);rect(72,20,96,24);rect(94,17,98,27);rect(44,11,64,15);line(47,15,47,18);line(61,15,61,18);ImVec2 stock[]={{5,18},{22,20},{24,28},{5,34}};poly(stock,4);ImVec2 grip[]={{30,27},{41,27},{37,43},{29,42}};poly(grip,4);ImVec2 mag[]={{46,28},{58,28},{62,42},{51,44}};poly(mag,4);if(item==41)rect(63,27,85,32);}
    }else if(ammo){for(int i=0;i<3;++i){float x=28+i*17.f;rect(x,16,x+10,40);ImVec2 tip[]={{x,16},{x+5,6},{x+10,16}};poly(tip,3);rect(x-1,39,x+11,43);}}
    else if(medical){if(item==33){line(29,40,71,7);line(29,32,37,41);rect(42,15,61,32,false);line(64,7,73,16);}else{rect(22,12,78,43,false);rect(39,7,61,13,false);rect(46,19,54,36);rect(36,24,64,31);}}
    else if(item==25||item==26){dl->AddCircleFilled(p(50,30),size*.27f,color,14);rect(43,9,57,17);line(48,9,63,5);line(63,5,72,12);line(72,12,62,18);}
    else if(item>=36&&item<=38){ImVec2 vest[]={{32,7},{43,12},{57,12},{68,7},{76,21},{68,25},{68,44},{32,44},{32,25},{24,21}};poly(vest,10);}
    else if(item==50){line(14,39,82,10);line(20,43,78,18);line(67,9,88,3);}
    else{bool scp=item==17||item==18||item==31||item==32||item==42||item==43||item==44||item==45||item==46||item==49||item==51||item==55||item==59||item==68||item==69;
        if(scp){dl->AddCircle(p(50,25),size*.38f,color,20,size*.065f);for(int i=0;i<3;++i){float a=i*2.0943951f-1.5707963f;ImVec2 points[3]={p(50+7*cosf(a),25+7*sinf(a)),p(50+17*cosf(a+.5f),25+17*sinf(a+.5f)),p(50+17*cosf(a-.5f),25+17*sinf(a-.5f))};dl->AddTriangleFilled(points[0],points[1],points[2],color);}}
        else{rect(30,8,70,42,false);line(32,10,68,40);line(68,10,32,40);}}
}
}
