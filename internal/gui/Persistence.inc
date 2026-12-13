// Included inside gui.cpp's private namespace; files contain UI data only.
std::wstring trackedDirectory;
std::string observedState,savedState,observedPreferences;
std::string activeConfig="Global";
float saveQuietTime=0;
bool persistenceReady=false,sessionWritePending=false;
std::filesystem::path StateDirectory(){
 wchar_t path[32768]{};
 if(GetEnvironmentVariableW(L"SOUFIW_MENU_STATE_DIR",path,32768))return path;
 if(GetEnvironmentVariableW(L"LOCALAPPDATA",path,32768))return std::filesystem::path(path)/L"InhookInternal";
 return {};
}
std::filesystem::path ConfigPath(const std::string& name){
 // A name is data, never a relative path.
 unsigned long long hash=14695981039346656037ull;for(unsigned char c:name){hash^=c;hash*=1099511628211ull;}
 std::wostringstream file;file<<std::hex<<std::setw(16)<<std::setfill(L'0')<<hash<<L".cfg";
 return StateDirectory()/L"configs"/file.str();
}
std::string SerializeValues(bool preferences=false){
 std::ostringstream out;out<<std::setprecision(9);
 out<<"@ui-version 2\n";
 out<<"@theme "<<themeIndex<<'\n';
 if(!preferences){
  out<<"@active "<<std::quoted(activeConfig)<<'\n';
  auto& o=demo_overlays::Settings();out<<"@overlays ";for(bool b:o.items)out<<b<<' ';
  out<<o.build<<' '<<o.twelveHour<<' '<<o.watermarkTransparent<<' '<<o.anchor<<' '<<o.hotkeyStyle<<' '
     <<o.rightAligned<<' '<<o.dynamicHeader<<' '<<o.hotkeysTransparent<<' '<<o.showEnemies<<' '<<o.showTeammates<<' '
     <<o.spectatorsTransparent<<' '<<o.indicators<<' '<<o.automatic<<'\n';
  auto layout=demo_overlays::GetLayout();out<<"@layout "<<layout.hotkeys.x<<' '<<layout.hotkeys.y<<' '<<layout.spectators.x<<' '<<layout.spectators.y<<' '<<layout.watermark.x<<' '<<layout.watermark.y<<' '<<layout.positioned<<'\n';
 }
 for(const auto& [key,v]:values){
  if(preferences&&key.find("settings/")!=0)continue;
  out<<std::quoted(key)<<' '<<v.on<<' '<<v.number<<' '<<v.choice<<' '<<v.mask;
  for(float c:v.color)out<<' '<<c;out<<'\n';
 }
 return out.str();
}
bool AtomicWrite(const std::filesystem::path& path,const std::string& data){
 if(path.empty()||StateDirectory().empty())return false;
 std::error_code error;std::filesystem::create_directories(path.parent_path(),error);if(error)return false;
 auto temporary=path;temporary+=L".tmp-"+std::to_wstring(GetCurrentProcessId());
 {std::ofstream file(temporary,std::ios::binary|std::ios::trunc);file.write(data.data(),data.size());file.close();if(!file){std::filesystem::remove(temporary,error);return false;}}
 if(MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
 std::filesystem::remove(temporary,error);return false;
}
bool ReadState(const std::filesystem::path& path,const std::string* expectedName=nullptr){
 std::error_code error;auto size=std::filesystem::file_size(path,error);if(error||size>2*1024*1024)return false;
 std::ifstream file(path,std::ios::binary);if(!file)return false;
 auto loaded=path.filename()==L"preferences.cfg"?values:std::map<std::string,Value>{};
 auto options=demo_overlays::Settings();auto layout=demo_overlays::GetLayout();
 int theme=themeIndex,version=0,count=0;std::string active=activeConfig,line;
 if(expectedName){std::string marker,name;if(!std::getline(file,line))return false;std::istringstream row(line);if(!(row>>marker>>std::quoted(name))||marker!="@name"||name!=*expectedName)return false;}
 while(std::getline(file,line)){
  if(++count>4096||line.size()>4096)return false;if(line.empty())continue;
  std::istringstream row(line);std::string key;if(!(row>>std::quoted(key)))return false;
  if(key=="@ui-version"){if(!(row>>version)||version!=2)return false;continue;}
  if(key=="@theme"){if(!(row>>theme)||theme<0||theme>2)return false;continue;}
  if(key=="@active"){if(!(row>>std::quoted(active))||active.empty()||active.size()>63)return false;continue;}
  if(key=="@overlays"){
   for(auto& b:options.items)if(!(row>>b))return false;
   if(!(row>>options.build>>options.twelveHour>>options.watermarkTransparent>>options.anchor>>options.hotkeyStyle>>options.rightAligned>>options.dynamicHeader>>options.hotkeysTransparent>>options.showEnemies>>options.showTeammates>>options.spectatorsTransparent>>options.indicators>>options.automatic))return false;
   options.anchor=ImClamp(options.anchor,0,4);options.hotkeyStyle=ImClamp(options.hotkeyStyle,0,1);continue;
  }
  if(key=="@layout"){
   if(!(row>>layout.hotkeys.x>>layout.hotkeys.y>>layout.spectators.x>>layout.spectators.y>>layout.watermark.x>>layout.watermark.y>>layout.positioned))return false;
   for(auto* pos:{&layout.hotkeys,&layout.spectators,&layout.watermark})if(!std::isfinite(pos->x)||!std::isfinite(pos->y)||fabsf(pos->x)>100000||fabsf(pos->y)>100000)return false;continue;
  }
  if(key.size()>199)return false;
  if(key.rfind("settings/",0)!=0&&key.rfind("original/",0)!=0&&!(key.size()>2&&key[0]>='0'&&key[0]<='8'&&key[1]=='/'))return false;
  Value value;if(!(row>>value.on>>value.number>>value.choice>>value.mask))return false;
  for(float& color:value.color){if(!(row>>color)||!std::isfinite(color))return false;color=ImClamp(color,0.f,1.f);}loaded[key]=value;
 }
 if(file.bad()||version!=2)return false;
 values=std::move(loaded);themeIndex=theme;activeConfig=expectedName?*expectedName:active;
 demo_overlays::Settings()=options;demo_overlays::SetLayout(layout);return true;
}
bool AutoSaveEnabled(){return State(T("settings_main_auto_save",true)).on;}
void ResetPersistenceTracker(){trackedDirectory.clear();observedState.clear();savedState.clear();observedPreferences.clear();saveQuietTime=0;persistenceReady=false;activeConfig="Global";}
void TrackCurrent(){
 trackedDirectory=StateDirectory().wstring();observedState=savedState=SerializeValues();observedPreferences=SerializeValues(true);saveQuietTime=0;persistenceReady=true;
}
void LoadPersistent(){
 auto dir=StateDirectory();if(dir.empty())return;
 ReadState(dir/L"preferences.cfg");bool enabled=AutoSaveEnabled();
 if(enabled){ReadState(dir/L"ui-state.cfg");ReadState(dir/L"preferences.cfg");}
 strncpy_s(configName,activeConfig.c_str(),_TRUNCATE);
 std::error_code error;auto directory=dir/L"configs";
 for(std::filesystem::directory_iterator it(directory,error),end;!error&&it!=end;it.increment(error)){
  if(it->path().extension()!=L".cfg")continue;std::ifstream file(it->path());std::string first,marker,name;
  if(std::getline(file,first)){std::istringstream row(first);if(row>>marker>>std::quoted(name))if(marker=="@name"&&!name.empty()&&name.size()<64&&std::find(configs.begin(),configs.end(),name)==configs.end())configs.push_back(name);}
 }
 ApplyPalette(themeIndex);TrackCurrent();
}
bool WriteCurrent(const std::string& state){
 std::ostringstream named;named<<"@name "<<std::quoted(activeConfig)<<'\n'<<state;
 if(!AtomicWrite(ConfigPath(activeConfig),named.str()))return false;
 sessionWritePending=!AtomicWrite(StateDirectory()/L"ui-state.cfg",state);
 observedState=state;saveQuietTime=0;if(!sessionWritePending)savedState=state;return true;
}
void TickPersistence(bool menuVisible,bool force=false){
 if(trackedDirectory!=StateDirectory().wstring()||!persistenceReady){TrackCurrent();return;}
 auto prefs=SerializeValues(true);
 if(prefs!=observedPreferences&&AtomicWrite(StateDirectory()/L"preferences.cfg",prefs))observedPreferences=prefs;
 auto state=SerializeValues();
 if(state!=observedState){observedState=state;saveQuietTime=0;}else saveQuietTime+=ImGui::GetIO().DeltaTime;
 if(AutoSaveEnabled()&&state!=savedState&&(force||!menuVisible||saveQuietTime>=.5f))WriteCurrent(state);
}
void Save(){
 if(!configName[0]){status="Enter a config name";return;}auto previous=activeConfig;activeConfig=configName;
 bool ok=WriteCurrent(SerializeValues());
 if(ok){snapshots[activeConfig]=values;if(std::find(configs.begin(),configs.end(),activeConfig)==configs.end())configs.push_back(activeConfig);AtomicWrite(StateDirectory()/L"preferences.cfg",SerializeValues(true));}
 else{activeConfig=previous;strncpy_s(configName,previous.c_str(),_TRUNCATE);}
 status=ok?(sessionWritePending?"Saved; session state pending":"Saved"):"Save failed";
}
void Load(){
 std::string name=configName;bool loaded=ReadState(ConfigPath(name),&name);
 if(loaded){activeConfig=name;strncpy_s(configName,name.c_str(),_TRUNCATE);ApplyPalette(themeIndex);status="Loaded";observedState=SerializeValues();saveQuietTime=0;}
 else{strncpy_s(configName,activeConfig.c_str(),_TRUNCATE);status="Config not found";}
}
void DeleteConfig(){
 std::string name=configName;std::error_code error;std::filesystem::remove(ConfigPath(name),error);
 if(error){status="Delete failed";return;}
 configs.erase(std::remove(configs.begin(),configs.end(),name),configs.end());snapshots.erase(name);
 if(activeConfig==name){
  activeConfig="Global";strcpy_s(configName,"Global");auto preferences=values;values.clear();
  const std::string fallback="Global";if(name!="Global")ReadState(ConfigPath(fallback),&fallback);
  for(auto& entry:preferences)if(entry.first.rfind("settings/",0)==0)values[entry.first]=entry.second;
  ApplyPalette(themeIndex);if(std::find(configs.begin(),configs.end(),"Global")==configs.end())configs.push_back("Global");
  AtomicWrite(StateDirectory()/L"ui-state.cfg",SerializeValues());savedState=observedState=SerializeValues();saveQuietTime=0;
 }
 status="Deleted";
}
