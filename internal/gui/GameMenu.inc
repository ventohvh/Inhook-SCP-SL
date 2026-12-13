// Stable IDs preserve existing saved profiles.
int worldView=0,mainView=0;
Row GameColor(const char* label,unsigned id,ImU32 initial){Row row{};row.type=Color;row.key=label;row.initialColor=initial;return GameRow(row,id);}
float WorldFeaturesPage(){
    if(worldView==0){
        Card(212,118,292,"Items",{GameToggle("Item ESP",30,false),GameToggle("Keycards",31),GameToggle("Weapons",32),GameToggle("Ammunition",110),GameToggle("Medical items",33),GameToggle("SCP items / Micro HID",34),GameToggle("Grenades",35),GameToggle("Armor",111),GameToggle("Other items",36,false)});
        Card(524,118,292,"Distance",{GameToggle("Per-category distance",120),GameRow(S("All items",5,1000,100," m"),37),GameRow(S("Keycards",5,500,100," m"),112),GameRow(S("Weapons",5,500,80," m"),113),GameRow(S("Ammunition",5,500,60," m"),114),GameRow(S("Medical items",5,500,60," m"),115),GameRow(S("SCP items",5,500,100," m"),116),GameRow(S("Grenades",5,500,60," m"),117),GameRow(S("Armor",5,500,60," m"),118),GameRow(S("Other",5,500,40," m"),119)});
    }else if(worldView==1){
        Card(212,118,292,"Useful loot",{[](){auto r=GameRow(D("Priority","Off|Highlight|Only useful"),122);r.initial=1;return r;}(),GameRow(M("Categories","Keycards|Weapons|Ammunition|Medical|SCP items|Grenades|Armor|Other",13),123),GameToggle("Matching ammo only",121,false)});
        Card(524,118,292,"Keycard access",{GameRow(M("Required access","Checkpoints|Exit gates|Intercom|Warhead|Containment 1|Containment 2|Containment 3|Armory 1|Armory 2|Armory 3|SCP override"),38),GameToggle("Require all selected",39,false)});
        Card(524,248,292,"Labels",{GameToggle("Avoid overlap",130),GameToggle("Label background",131),GameToggle("Distance fade",132),GameRow(S("Maximum labels",10,200,80),133)});
    }else if(worldView==2){
        Card(212,118,292,"Navigation",{GameToggle("Navigation ESP",40,false),GameToggle("Rooms",41),GameToggle("Gate A / Gate B",42),GameToggle("SCP-914",124),GameToggle("Micro HID room",125),GameToggle("Checkpoints",126),GameToggle("Elevators",43),GameToggle("Generators",44),GameToggle("Intercom",45)});
        Card(524,118,292,"Display",{GameRow(S("Navigation distance",20,2000,300," m"),46),GameToggle("Show distance",127),GameToggle("Timers window",83,false)});
    }else if(worldView==3){
        Card(212,118,292,"Light and visibility",{GameToggle("Fullbright",50,false),GameToggle("Remove fog",51,false),GameToggle("Reduce post processing",52,false),GameToggle("Reduce flash effects",53,false)});
    }
    if(worldView==4){
        Card(212,118,292,"Dropped items",{GameToggle("Item icons",190),GameToggle("Item names",191),GameToggle("Item distance text",193),GameRow(S("Icon size",14,48,24," px"),192)});
        Text(ImVec2(539,99),"ICONS",muted,12);
        draw->AddRectFilled(base+ImVec2(524,118),base+ImVec2(816,444),P(12),7);
        const int ids[]={0,20,22,14,17,25,37,12};const char* labels[]={"Keycard","Rifle","Ammo","Medical","SCP item","Grenade","Armor","Other"};
        for(int i=0;i<8;++i){float x=597+(i%2)*146.f,y=149+(i/2)*78.f;
            if(auto image=resources::ItemIcon(ids[i])){float fit=std::min(70.f/image->width,36.f/image->height);
                draw->AddImageRounded((ImTextureID)(intptr_t)image->texture,base+ImVec2(x-image->width*fit*.5f,y-18),base+ImVec2(x+image->width*fit*.5f,y-18+image->height*fit),{0,0},{1,1},IM_COL32_WHITE,0);
            }
            Text(ImVec2(x-30,y+22),labels[i],muted,12);
        }
    }
    return 525;
}
float ChamsPage(){
    Card(212,118,292,"Targets",{GameToggle("Player chams",170,false),GameToggle("Weapon / hands chams",171,false),GameToggle("Dropped item chams",172,false),GameToggle("Hidden pass",173,false),GameToggle("Enemies only",188,false),GameRow(S("Chams distance",5,500,150," m"),189)});
    Card(524,118,292,"Material",{GameRow(D("Material style","Flat|Lit|Metallic|Glass|Glow"),174),GameRow(S("Opacity",5,100,100,"%"),179),GameRow(S("Metallic",0,100,80,"%"),180),GameRow(S("Smoothness",0,100,70,"%"),181),GameRow(S("Glow intensity",1,10,2),182)});
    Card(212,377,292,"Colors",{GameColor("Visible players",175,IM_COL32(38,179,255,255)),GameColor("Hidden players",176,IM_COL32(255,64,51,255)),GameColor("Weapon / hands",177,IM_COL32(204,77,255,255)),GameColor("Dropped items",178,IM_COL32(255,191,38,255))});
    Card(524,340,292,"Tone and animation",{GameRow(S("Saturation",0,100,100,"%"),186),GameRow(S("Brightness",10,200,100,"%"),187),GameToggle("Rainbow",183,false),GameToggle("Pulse",185,false),GameRow(S("Animation speed",1,100,20),184)});
    if(*scp::ChamsStatus())Text(ImVec2(227,540),scp::ChamsStatus(),muted,11);
    return 580;
}
float AimFeaturesPage(){
    Card(212,118,292,"Aim",{GameToggle("pSilent aim",60,false),GameRow(S("FOV",1,80,10," deg"),61),GameRow(D("Target bone","Head|Neck|Chest|Pelvis"),63),GameToggle("Visibility check",64),GameToggle("Enemies only",65),GameRow(S("Aim distance",5,500,150," m"),66),GameToggle("FOV circle",67),GameToggle("Target line",68,false)});
    Card(524,118,292,"Weapon",{GameToggle("Triggerbot",70,false),GameRow(S("Trigger delay",0,500,120," ms"),71),GameToggle("Camera recoil",72,false),GameRow(S("Recoil remaining",0,100,30,"%"),73)});
    if(*scp::AimStatus())Text(ImVec2(227,490),scp::AimStatus(),muted,11);
    return 520;
}
float UtilityFeaturesPage(){
    Card(212,118,292,"Movement",{GameToggle("Bunnyhop",80,false),GameBind("Bunnyhop key",106,ImGuiKey_Space),GameMode("Bunnyhop mode",107,1),GameToggle("Freecam",81,false),GameRow(S("Freecam speed",1,30,8," m/s"),82)});
    Card(524,118,292,"Generators",{GameToggle("Generator status",83,false)});
    Card(524,192,292,"Native noclip",{GameToggle("Noclip",220,false),GameBind("Noclip key",221,ImGuiKey_F7),GameMode("Noclip mode",222,2)});
    if(*scp::NoclipStatus())Text(ImVec2(539,307),scp::NoclipStatus(),muted,10);
    Card(212,340,292,"Camera",{GameToggle("Third person",160,false),GameRow(S("Camera distance",50,600,250," cm"),161),GameRow(S("Camera height",-50,100,15," cm"),162),GameToggle("Camera collision",163),GameBind("Third person key",166,ImGuiKey_F5),GameMode("Third person mode",167,2)});
    Card(524,340,292,"Local model",{[](){auto r=GameToggle("RobotExpressive",164,false);r.tooltip="Local model. Enable Third person and press F5. Other players keep seeing the original character.";return r;}(),GameRow(S("Model scale",50,150,100,"%"),165)});
    if(*scp::CameraStatus())Text(ImVec2(539,473),scp::CameraStatus(),muted,12);
    return 590;
}
void ReadFeatureOptions(scp::Options& o){
    auto flag=[](const char* label,unsigned id,bool initial=false){return State(GameToggle(label,id,initial)).on;};
    auto number=[](const char* label,unsigned id,int lo,int hi,int initial){return ImClamp(State(GameRow(S(label,lo,hi,initial),id)).number,lo,hi);};
    o.chamsPlayers=flag("Player chams",170);o.chamsWeapon=flag("Weapon / hands chams",171);o.chamsLoot=flag("Dropped item chams",172);o.chamsHidden=flag("Hidden pass",173);o.chamsEnemies=flag("Enemies only",188);
    o.chamsStyle=ImClamp(State(GameRow(D("Material style",""),174)).choice,0,4);o.chamsOpacity=number("Opacity",179,5,100,100);o.chamsMetallic=number("Metallic",180,0,100,80);o.chamsSmoothness=number("Smoothness",181,0,100,70);o.chamsGlow=number("Glow intensity",182,1,10,2);
    o.chamsRainbow=flag("Rainbow",183);o.chamsPulse=flag("Pulse",185);o.chamsSpeed=number("Animation speed",184,1,100,20);o.chamsSaturation=number("Saturation",186,0,100,100);o.chamsBrightness=number("Brightness",187,10,200,100);o.chamsDistance=number("Chams distance",189,5,500,150);
    const ImU32 colors[]={IM_COL32(38,179,255,255),IM_COL32(255,64,51,255),IM_COL32(204,77,255,255),IM_COL32(255,191,38,255)};
    for(int i=0;i<4;++i){auto& v=State(GameColor("Chams color",175+i,colors[i]));std::copy(v.color,v.color+4,o.chamsColors[i]);}
    o.itemIcons=flag("Item icons",190,true);o.itemNames=flag("Item names",191,true);o.itemDistanceText=flag("Item distance text",193,true);o.itemIconSize=number("Icon size",192,14,48,24);
    o.espPreview=flag("ESP preview",200,true);o.previewYaw=number("Preview rotation",201,-180,180,25);
    o.nameAnchor=ImClamp(State(GameRow(D("Name position",""),202)).choice,0,3);auto info=GameRow(D("Info position",""),203);info.initial=1;o.infoAnchor=ImClamp(State(info).choice,0,3);o.healthSide=ImClamp(State(GameRow(D("HP side",""),204)).choice,0,1);
    o.health=flag("Health text",14,true);o.healthBar=flag("Health bar",15,true);
    o.items=flag("Item ESP",30);o.keycards=flag("Keycards",31,true);o.weapons=flag("Weapons",32,true);
    o.medical=flag("Medical items",33,true);o.scpItems=flag("SCP items / Micro HID",34,true);o.grenades=flag("Grenades",35,true);o.otherItems=flag("Other items",36);
    o.ammo=flag("Ammunition",110,true);o.armor=flag("Armor",111,true);o.categoryDistances=flag("Per-category distance",120,true);
    const int ranges[]={100,80,60,60,100,60,60,40};
    for(int i=0;i<8;++i)o.itemRanges[i]=number("Item range",112+i,5,500,ranges[i]);
    o.compatibleAmmo=flag("Matching ammo only",121);auto priority=GameRow(D("Priority",""),122);priority.initial=1;o.lootMode=ImClamp(State(priority).choice,0,2);
    o.usefulCategories=State(GameRow(M("Categories","",13),123)).mask&255u;
    o.nav914=flag("SCP-914",124,true);o.navMicro=flag("Micro HID room",125,true);o.navCheckpoints=flag("Checkpoints",126,true);o.navDistanceText=flag("Show distance",127,true);
    o.declutter=flag("Avoid overlap",130,true);o.labelBackground=flag("Label background",131,true);o.fadeLabels=flag("Distance fade",132,true);o.maxLabels=number("Maximum labels",133,10,200,80);
    o.textSize=number("Text size",134,10,20,14);o.hideDistantNames=flag("Limit player names",135);o.nameDistance=number("Name distance",136,10,500,80);
    o.boxWidth=number("Box width",210,50,220,140);
    o.noclip=flag("Noclip",220);o.noclipBind={State(GameBind("Noclip key",221,ImGuiKey_F7)).number,ImClamp(State(GameMode("Noclip mode",222,2)).choice,0,3)};
    o.boxStyle=ImClamp(State(GameRow(D("Box style",""),137)).choice,0,1);
    const char* roles[]={"SCP","MTF / Guard","Chaos","Class-D","Scientist","Other roles"};
    for(int i=0;i<6;++i){auto& v=State(GameColor(roles[i],140+i,o.roleTints[i]));o.roleTints[i]=ImGui::ColorConvertFloat4ToU32({v.color[0],v.color[1],v.color[2],v.color[3]});}
    o.itemDistance=number("Item distance",37,5,1000,100);
    o.cardPermissions=State(GameRow(M("Required access",""),38)).mask&2047u;o.cardRequireAll=flag("Require all selected",39);
    o.navigation=flag("Navigation ESP",40);o.navRooms=flag("Rooms",41,true);o.navExits=flag("Gate A / Gate B",42,true);o.navLifts=flag("Elevators",43,true);o.navGenerators=flag("Generators",44,true);o.navIntercom=flag("Intercom",45,true);
    o.navDistance=number("Navigation distance",46,20,2000,300);
    o.fullbright=flag("Fullbright / room lights",50);o.noFog=flag("Remove fog",51);o.noPostFX=flag("Reduce post processing",52);o.noFlash=flag("Reduce flash / visual effects",53);
    o.aim=flag("pSilent aim",60);o.aimFov=number("FOV",61,1,80,10);
    o.aimBone=ImClamp(State(GameRow(D("Target bone",""),63)).choice,0,3);o.aimVisibility=flag("Visibility check",64,true);o.aimEnemies=flag("Enemies only",65,true);
    o.aimDistance=number("Aim distance",66,5,500,150);o.aimFovCircle=flag("FOV circle",67,true);o.aimTargetLine=flag("Target line",68);
    o.trigger=flag("Triggerbot",70);o.triggerDelay=number("Trigger delay",71,0,500,120);
    o.recoil=flag("Camera recoil",72);o.recoilScale=number("Recoil remaining",73,0,100,30);
    o.bunnyhop=flag("Bunnyhop",80);o.freecam=flag("Freecam",81);o.freecamSpeed=number("Freecam speed",82,1,30,8);
    o.timers=flag("Generator status",83);
    o.thirdPerson=flag("Third person",160);o.cameraDistance=number("Camera distance",161,50,600,250);o.cameraHeight=number("Camera height",162,-50,100,15);
    o.cameraCollision=flag("Camera collision",163,true);o.customModel=flag("RobotExpressive",164);o.modelScale=number("Model scale",165,50,150,100);
    o.thirdPersonBind={State(GameBind("Third person key",166,ImGuiKey_F5)).number,ImClamp(State(GameMode("Third person mode",167,2)).choice,0,3)};
    auto bind=[](const char* key,const char* mode,unsigned id,int initialKey,int initialMode){return scp::Bind{State(GameBind(key,id,initialKey)).number,ImClamp(State(GameMode(mode,id+1,initialMode)).choice,0,3)};};
    o.aimBind=bind("Aim key","Aim mode",100,ImGuiKey_MouseRight,1);
    o.triggerBind=bind("Trigger key","Trigger mode",102,ImGuiKey_MouseX1,1);
    o.freecamBind=bind("Freecam key","Freecam mode",104,ImGuiKey_F6,2);
    o.bhopBind=bind("Bunnyhop key","Bunnyhop mode",106,ImGuiKey_Space,1);
    o.panicKey=State(GameBind("Panic key",108,ImGuiKey_Pause)).number;
}
