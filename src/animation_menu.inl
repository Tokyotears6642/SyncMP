// Included in menu.cpp's private UI namespace.
namespace motion {
using namespace syncmp::copyanim;
namespace fs=std::filesystem;
struct LibraryView {
    Browser browser;
    syncmp::animpreview::Preview preview;
    syncmp::animpreview::Frame frame;
    char query[80]{};
    std::string library;
    int category=All, selected=0;
    bool dirty=true,loaded=false,paused=false,loop=false,saveFailed=false;
    float elapsed=0,yaw=.30f;
    fs::path file() const {return state.gameRoot/"SyncMP"/"Settings"/"AnimationFavorites.txt";}
    void init(){
        if(!browser.rows.empty())return;
        browser.init();
        if(state.gameRoot.empty())return;
        std::ifstream input(file());int key=0;
        for(int i=0;i<3000&&input>>key;++i)
            if(identify(key)||(key<0&&key>=-68&&special(-key)))browser.favorites.insert(key);
    }
    void favorite(){
        if(!browser.favorites.erase(selected))browser.favorites.insert(selected);
        dirty=category==Favorites;
        if(state.gameRoot.empty()){saveFailed=true;return;}
        auto path=file(),tmp=path;tmp+=L".tmp";
        std::ofstream output(tmp);
        for(auto id:browser.favorites)output<<id<<'\n';
        output.close();
        saveFailed=!output||!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    }
    void choose(const Record& row){
        if(selected==row.key)return;
        selected=row.key;elapsed=0;paused=false;yaw=.30f;
        auto g=row.pose;
        loop=g&&repeat(*g);
        loaded=g&&g->kind!=Kind::object&&preview.load(state.gameRoot,g->id,g->lib,g->name);
    }
};
LibraryView libraryView;
void star(ImDrawList* dl,ImVec2 center,float radius,bool filled){
    ImVec2 points[10];
    for(int i=0;i<10;++i){
        float a=i*.62831853f-1.57079633f,r=i%2?radius*.47f:radius;
        points[i]={center.x+r*cosf(a),center.y+r*sinf(a)};
    }
    if(filled)for(int i=0;i<10;++i)dl->AddTriangleFilled(center,points[i],points[(i+1)%10],amber);
    dl->AddPolyline(points,10,filled?amber:muted,ImDrawFlags_Closed,s(1.6f));
}
void mannequin(ImDrawList* dl,ImVec2 p,ImVec2 size,const syncmp::animpreview::Frame& f,float yaw){
    if(f.joints.size()!=21)return;
    struct Point{float x,y,depth;};
    std::array<Point,21> points{};
    float left=1000,right=-1000,top=1000,bottom=-1000;
    for(int i=0;i<21;++i){
        auto& j=f.joints[i];
        float depth=j.x*sinf(yaw)+j.y*cosf(yaw);
        float x=j.x*cosf(yaw)-j.y*sinf(yaw),y=-j.z-depth*.105f;
        points[i]={x,y,depth};
        left=std::min(left,x);right=std::max(right,x);
        top=std::min(top,y);bottom=std::max(bottom,y);
    }
    float scale=std::min(size.x/std::max(1.4f,right-left+.34f),size.y/std::max(1.92f,bottom-top+.42f));
    auto pos=[&](int i){return ImVec2{p.x+size.x*.5f+scale*(points[i].x-(left+right)*.5f),
                                      p.y+size.y*.49f+scale*(points[i].y-(top+bottom)*.5f)};};
    auto floor=ImVec2{p.x+size.x*.5f,p.y+size.y*.49f+scale*((bottom-top)*.5f+.06f)};
    dl->AddEllipseFilled(floor,{scale*.5f,scale*.073f},IM_COL32(6,6,12,166));
    dl->AddEllipse(floor,{scale*.55f,scale*.093f},IM_COL32(150,116,236,140),0,48,s(1.3f));
    std::array<int,21> order{};for(int i=0;i<21;++i)order[i]=i;
    std::stable_sort(order.begin(),order.end(),[&](int a,int b){return points[a].depth>points[b].depth;});
    auto capsule=[&](ImVec2 a,ImVec2 b,float ra,float rb,ImU32 color){
        float dx=b.x-a.x,dy=b.y-a.y,len=std::max(.01f,std::hypot(dx,dy));
        float nx=-dy/len,ny=dx/len;
        auto side=[&](ImVec2 t,float r){return ImVec2{t.x+nx*r,t.y+ny*r};};
        dl->AddQuadFilled(side(a,-ra),side(b,-rb),side(b,rb),side(a,ra),color);
        dl->AddCircleFilled(a,ra,color,20);dl->AddCircleFilled(b,rb,color,20);
    };
    for(int i:order){
        int parent=f.joints[i].parent;
        if(i==0||parent<0||parent>=21)continue;
        auto a=pos(parent),b=pos(i);
        if(i==13||i==17||i==5||i==9)continue;
        if(i==2){
            auto center=pos(2),hip=pos(0);
            auto adjust=[&](ImVec2 p,float k){return ImVec2{p.x+(hip.x-center.x)*k,p.y+(hip.y-center.y)*k};};
            capsule(pos(1),center,scale*.131f,scale*.15f,IM_COL32(148,117,246,255));
            capsule(adjust(pos(5),.08f),adjust(pos(9),.08f),scale*.074f,scale*.074f,IM_COL32(157,127,255,255));
            capsule(adjust(pos(1),-.10f),adjust(center,.12f),scale*.132f,scale*.167f,IM_COL32(157,127,255,255));
            continue;
        }
        if(i==1){
            capsule(pos(13),pos(17),scale*.086f,scale*.086f,IM_COL32(98,94,151,255));
            capsule(a,b,scale*.137f,scale*.133f,IM_COL32(125,95,224,255));continue;
        }
        if(i==4){
            capsule(a,b,scale*.05f,scale*.058f,IM_COL32(178,168,222,255));
            dl->AddEllipseFilled(b,{scale*.099f,scale*.123f},IM_COL32(234,229,255,255),0,24);
            continue;
        }
        bool leg=i>=14,back=points[i].depth>points[2].depth;
        int part=(i-(leg?14:6))%4;
        float ra=i==3?.058f:leg?(part==0?.083f:part==1?.058f:.034f):(part==0?.058f:.044f);
        float rb=i==3?.05f:leg?(part==0?.057f:part==1?.035f:.045f):(part==1?.029f:.043f);
        ImU32 tint=leg?(back?IM_COL32(112,108,164,255):IM_COL32(148,144,194,255)):
            (back?IM_COL32(174,163,220,255):IM_COL32(215,205,253,255));
        if(!leg&&part==0){
            ImVec2 mid{(a.x+b.x)*.5f,(a.y+b.y)*.5f};
            capsule(mid,b,scale*.05f,scale*rb,tint);
            capsule(a,mid,scale*.068f,scale*.06f,back?IM_COL32(120,93,208,255):IM_COL32(159,129,255,255));
        }else capsule(a,b,scale*ra,scale*rb,tint);
    }
}
void stage(LibraryView& view,const Record& row,float height){
    auto p=ImGui::GetCursorScreenPos();ImVec2 size{ImGui::GetContentRegionAvail().x,height};
    auto q=ImVec2{p.x+size.x,p.y+size.y};
    auto dl=ImGui::GetWindowDrawList();
    ImGui::InvisibleButton("##orbit",size);
    if(ImGui::IsItemActive())view.yaw+=ImGui::GetIO().MouseDelta.x*.012f;
    dl->PushClipRect(p,q,true);
    dl->AddRectFilledMultiColor(p,q,IM_COL32(18,18,31,255),IM_COL32(18,18,31,255),
                              IM_COL32(45,37,72,255),IM_COL32(45,37,72,255));
    auto line=IM_COL32(154,131,209,36);
    for(int j=-7;j<=7;++j)dl->AddLine({p.x+size.x*(.5f+j*.08f),p.y+size.y*.76f},
        {p.x+size.x*(.5f+j*.19f),q.y},line);
    for(float z:{.76f,.8f,.86f,.95f})dl->AddLine({p.x,p.y+size.y*z},{q.x,p.y+size.y*z},line);
    bool showing=view.loaded&&view.preview.sample(view.elapsed,view.frame);
    if(showing){
        mannequin(dl,p,size,view.frame,view.yaw);
        dl->AddText(offset(p,11,9),muted,"Arrastrá para girar");
        char time[48];sprintf_s(time,"%.1f / %.1f s",view.frame.time,view.frame.duration);
        dl->AddText({q.x-s(11)-ImGui::CalcTextSize(time).x,p.y+s(9)},muted,time);
        if(!view.paused)view.elapsed=view.frame.time+ImGui::GetIO().DeltaTime;
    }else{
        const char* msg=!row.pose?"Acción sin gesto individual":row.pose->kind==Kind::object?
            "Animación de objeto":"Sin vista previa compatible";
        auto sz=ImGui::CalcTextSize(msg);
        dl->AddText({p.x+(size.x-sz.x)*.5f,p.y+(size.y-sz.y)*.5f},muted,msg);
    }
    dl->PopClipRect();
    ImGui::BeginDisabled(!showing);
    if(ImGui::Button(view.paused?"Seguir":"Pausa",{s(75),0}))view.paused=!view.paused;
    ImGui::SameLine();ImGui::SetNextItemWidth(-1);
    float cur=showing?view.frame.time:0;
    if(ImGui::SliderFloat("##timeline",&cur,0,showing?view.frame.duration:1.f,"",ImGuiSliderFlags_NoInput))
        view.elapsed=std::min(cur,std::max(0.f,view.frame.duration-.0001f));
    ImGui::EndDisabled();
}
void render(){
    auto& view=libraryView;view.init();auto& list=view.browser;
    float width=ImGui::GetContentRegionAvail().x;
    float filter=std::min(width*.26f,s(180)),libw=std::min(width*.30f,s(216));
    ImGui::SetNextItemWidth(width-libw-filter-2*ImGui::GetStyle().ItemSpacing.x);
    view.dirty|=ImGui::InputTextWithHint("##animSearch","Buscar por nombre o ID",view.query,sizeof(view.query));
    ImGui::SameLine();ImGui::SetNextItemWidth(filter);
    if(ImGui::Combo("##source",&view.category,"Todo\0Reproducibles\0SA-MP\0Acciones\0Adultos\0Cinemáticas\0Objetos\0Favoritas\0")){
        view.library.clear();view.dirty=true;
    }
    ImGui::SameLine();ImGui::SetNextItemWidth(libw);
    if(ImGui::BeginCombo("##animLibrary",view.library.empty()?"Todas las bibliotecas":view.library.c_str(),ImGuiComboFlags_HeightLarge)){
        if(ImGui::Selectable("Todas las bibliotecas",view.library.empty())){view.library.clear();view.dirty=true;}
        for(auto& lib:list.libraries)if(ImGui::Selectable(lib.c_str(),lib==view.library)){
            view.library=lib;view.dirty=true;
        }
        ImGui::EndCombo();
    }
    if(view.dirty){list.filter(view.query,view.category,view.library);view.dirty=false;view.selected=0;}
    if(list.results.empty()){
        ImGui::Dummy(v(1,16));strongText(view.category==Favorites?"No hay favoritas con estos filtros":"No se encontraron animaciones");
        smallText("Usá la estrella para guardar un gesto en Favoritas.");
        if(ImGui::Button("Mostrar todo")){view.query[0]=0;view.category=All;view.library.clear();view.dirty=true;}
        return;
    }
    bool fresh=!view.selected;
    if(fresh)view.choose(list.rows[list.results.front()]);
    auto area=ImGui::GetContentRegionAvail();
    auto listWidth=std::min(s(343),area.x*.41f);
    ImGui::BeginChild("animList",{listWidth,0},ImGuiChildFlags_Borders);
    ImGui::TextColored(rgba(muted),"%u resultados",unsigned(list.results.size()));ImGui::Separator();
    ImGui::BeginChild("animRows",{0,0});
    if(fresh)ImGui::SetScrollY(0);
    ImGuiListClipper clipper;
    float h=s(53);clipper.Begin(int(list.results.size()),h+ImGui::GetStyle().ItemSpacing.y);
    while(clipper.Step())for(int i=clipper.DisplayStart;i<clipper.DisplayEnd;++i){
        auto& r=list.rows[list.results[i]];bool chosen=view.selected==r.key;
        ImGui::PushID(r.key);
        auto p=ImGui::GetCursorScreenPos();float w=ImGui::GetContentRegionAvail().x;
        if(ImGui::InvisibleButton("##gesture",{w,h},ImGuiButtonFlags_EnableNav))view.choose(r);
        auto* dl=ImGui::GetWindowDrawList();
        if(chosen||ImGui::IsItemHovered())dl->AddRectFilled(p,{p.x+w,p.y+h},chosen?selectedFill:hoverFill,s(4));
        if(chosen)dl->AddRectFilled(p,offset(p,3,53),accent);
        dl->AddText(strong,strong->FontSize,offset(p,12,5),chosen?accent:text,
            fitLabel(strong,strong->FontSize,r.title,w-s(44)).c_str());
        std::string sub=r.lib+"  /  "+(r.key>nativeCount?"Local ":"")+std::to_string(std::abs(r.key));
        dl->AddText(offset(p,12,27),muted,fitLabel(regular,regular->FontSize,sub,w-s(22)).c_str());
        if(list.favorites.contains(r.key))star(dl,{p.x+w-s(16),p.y+s(15)},s(8),true);
        ImGui::PopID();
    }
    ImGui::EndChild();ImGui::EndChild();ImGui::SameLine();
    ImGui::BeginChild("gestureDetail",{0,0},ImGuiChildFlags_Borders);
    auto& row=*std::find_if(list.rows.begin(),list.rows.end(),[&](const Record& r){return r.key==view.selected;});
    auto p=ImGui::GetCursorScreenPos();float w=ImGui::GetContentRegionAvail().x;
    strongText(fitLabel(strong,strong->FontSize,row.title,w-s(42)).c_str());
    smallText(fitLabel(regular,regular->FontSize,row.pose?label(*row.pose):actionName(-row.key),w-s(42)).c_str());
    ImVec2 next=ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos({p.x+w-s(38),p.y});
    if(ImGui::InvisibleButton("##favorite",v(38,38),ImGuiButtonFlags_EnableNav))view.favorite();
    bool saved=list.favorites.contains(row.key);
    star(ImGui::GetWindowDrawList(),{p.x+w-s(19),p.y+s(18)},s(12),saved);
    if(ImGui::IsItemHovered())ImGui::SetTooltip(saved?"Quitar de favoritas":"Guardar en favoritas");
    ImGui::SetCursorScreenPos(next);
    auto remaining=ImGui::GetContentRegionAvail().y;
    stage(view,row,std::max(s(112),remaining-ImGui::GetFrameHeight()-ImGui::GetTextLineHeight()-s(39)-4*ImGui::GetStyle().ItemSpacing.y));
    const char* hint=view.saveFailed?"No se pudo guardar el cambio de favoritas.":
        row.key>=cutFirst?"Cinemática · Solo vista previa":
        row.key>=extraFirst?"ID local · Depende de los archivos de tu GTA":
        row.key<0?(row.playable()?"Solo el gesto, sin efectos ni objetos":"Estado especial · Solo consulta"):
        row.playable()?"Vista del juego base · Espacio cancela la prueba":"Solo consulta · No se puede copiar a pie";
    smallText(fitLabel(regular,regular->FontSize,hint,w).c_str(),view.saveFailed?amber:muted);
    if(row.playable()){
        ImGui::Checkbox("Repetir",&view.loop);ImGui::SameLine();
        if(primary(w<s(342)?"Probar gesto":"Probar en mi personaje",{-1,s(38)})){
            Item it;it.key=std::to_string(row.pose->id);
            enqueue(view.loop?"animLoop":"anim",it);close();
        }
    }else smallText(row.key>=cutFirst?"Revisá el movimiento con la barra de tiempo.":"Buscá otro gesto en Reproducibles.");
    ImGui::EndChild();
}
}
void animationBrowser(){motion::render();}
