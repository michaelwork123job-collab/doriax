#include "Doriax.h"
#include "Shape.h"
#include "Model.h"
#include "Text.h"
#include "Light.h"
#include "Input.h"
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>
#include <string>
#include <fstream>
#include <random>
#include <queue>
#include <cstdio>
#include <cstdlib>
using namespace doriax;
namespace {
constexpr float PI=3.14159265f;
struct V {float x,z; V operator+(V b)const{return{x+b.x,z+b.z};} V operator-(V b)const{return{x-b.x,z-b.z};} V operator*(float f)const{return{x*f,z*f};}};
float len(V a){return std::sqrt(a.x*a.x+a.z*a.z);}
V norm(V a){return a*(1.f/std::max(.0001f,len(a)));}
float dot(V a,V b){return a.x*b.x+a.z*b.z;}
float clampf(float a,float b,float c){return std::max(b,std::min(c,a));}
struct Wall {V p,h;float height;};
Scene world,hud;
Camera cam(&world);
Light sun(&world);
Text top(&hud),bottom(&hud),hint(&hud),cross(&hud),feed(&hud);
std::vector<Wall> walls;
std::vector<Shape*> gun;
std::vector<Vector3> gunOffsets;
std::mt19937 rng(721);
float rnd(){return std::generate_canonical<float,24>(rng);}
struct Weapon {const char* name;int mag,reserve,price,damage;float interval,reload,spread;};
constexpr Weapon weapons[]={{"P9",12,48,0,32,.24f,1.2f,.009f},{"Viper SMG",25,100,1200,25,.085f,1.65f,.025f},{"AR-17",30,90,2700,36,.115f,1.9f,.012f}};
struct Fighter {V p{};int team=0,hp=100,armor=0,weapon=0,ammo=12,reserve=48,money=800,kills=0,deaths=0;float cooldown=0,reloading=0,think=0;int target=-1;std::vector<V> path;size_t wp=0;Object* root=nullptr;Shape *head=nullptr,*leg1=nullptr,*leg2=nullptr;float stride=0;};
std::array<Fighter,10> f;
int score[2]={0,0},roundNo=0;float clockTime=0,phaseTime=0,yaw=0,pitch=0,eye=1.65f,vy=0,kick=0,hudTime=0,hold=0;int phase=0;bool paused=false,planted=false;float fuse=0,botHold=0;V bombPos{};Shape* bomb=nullptr;std::string message="";int winner=-1;
constexpr V sites[2]={{-12,0},{12,0}};
constexpr int N=39;constexpr float cell=1.5f,origin=-28.5f;
bool grid[N*N];int idx(int x,int z){return z*N+x;}
V gridPos(int i){return {origin+(i%N)*cell,origin+(i/N)*cell};}
bool exists(const char* p){std::ifstream a(std::string("assets/")+p);return bool(a);}
Shape* box(float x,float y,float z,float w,float h,float d,Vector3 col,const char* tex=nullptr,bool solid=false){
 auto* s=new Shape(&world);s->createBox(w,h,d);s->setPosition(x,y,z);s->setColor(col.x,col.y,col.z);
 if(tex&&exists(tex)){s->setTexture(tex);if(exists("concrete_normal.jpg")){auto m=s->getMaterial();m.normalTexture=Texture("concrete_normal.jpg");m.roughnessFactor=.87f;s->setMaterial(m);}}s->setCastShadows(h>.2f);if(solid)walls.push_back({{x,z},{w*.5f,d*.5f},y+h*.5f});return s;
}
bool blocked(V p,float r=.37f){if(std::abs(p.x)>27-r||std::abs(p.z)>27-r)return true;for(auto&w:walls)if(std::abs(p.x-w.p.x)<w.h.x+r&&std::abs(p.z-w.p.z)<w.h.z+r)return true;return false;}
void move(Fighter& a,V delta){V p=a.p;for(int k=0;k<2;k++){V q=p+(k?V{0,delta.z}:V{delta.x,0});if(blocked(q))continue;bool hit=false;for(auto&b:f)if(&b!=&a&&b.hp>0&&len(q-b.p)<.68f&&len(q-b.p)<len(p-b.p))hit=true;if(!hit)p=q;}a.p=p;}
float rayWall(V a,V d,float maxDist){float best=maxDist;for(auto&w:walls){float lo=0,hi=best;for(int k=0;k<2;k++){float p=k?a.z:a.x,v=k?d.z:d.x,c=k?w.p.z:w.p.x,h=k?w.h.z:w.h.x;if(std::abs(v)<1e-6f){if(std::abs(p-c)>h){lo=1;hi=0;break;}}else{float t1=(c-h-p)/v,t2=(c+h-p)/v;if(t1>t2)std::swap(t1,t2);lo=std::max(lo,t1);hi=std::min(hi,t2);}}if(lo<=hi)best=lo;}return best;}
bool visible(V a,V b){float l=len(b-a);return rayWall(a,norm(b-a),l)>=l-.02f;}
int nearest(V p){int b=-1;float dd=1e9f;for(int i=0;i<N*N;i++)if(grid[i]){float d=len(gridPos(i)-p);if(d<dd){dd=d;b=i;}}return b;}
void pathfind(Fighter&a,V goal){int s=nearest(a.p),t=nearest(goal);a.path.clear();a.wp=0;if(s<0||t<0)return;std::array<int,N*N> prev;prev.fill(-1);std::queue<int> q;q.push(s);prev[s]=s;while(!q.empty()){int i=q.front();q.pop();if(i==t)break;for(auto d:std::array<int,4>{-1,1,-N,N}){int j=i+d;if(j<0||j>=N*N||(std::abs(d)==1&&j/N!=i/N)||!grid[j]||prev[j]>=0)continue;prev[j]=i;q.push(j);}}if(prev[t]<0)return;for(int i=t;i!=s;i=prev[i])a.path.push_back(gridPos(i));std::reverse(a.path.begin(),a.path.end());a.path.push_back(goal);}
void equip(Fighter&a,int w){a.weapon=w;a.ammo=weapons[w].mag;a.reserve=weapons[w].reserve;a.reloading=0;}
void damage(int i,int j,int dmg){auto&b=f[j];if(b.hp<=0)return;if(b.armor){int absorb=std::min(b.armor,dmg/3);b.armor-=absorb;dmg-=absorb;}b.hp=std::max(0,b.hp-dmg);if(!b.hp){f[i].kills++;b.deaths++;f[i].money=std::min(16000,f[i].money+300);message=(i==0?"YOU":("BOT "+std::to_string(i)))+std::string(" eliminated ")+(j==0?"YOU":("BOT "+std::to_string(j)));}}
void reload(Fighter&a){if(a.reloading<=0&&a.ammo<weapons[a.weapon].mag&&a.reserve>0)a.reloading=weapons[a.weapon].reload;}
void shoot(int i,V d,float vertical=0){auto&a=f[i];auto&w=weapons[a.weapon];if(a.hp<=0||a.cooldown>0||a.reloading>0)return;if(!a.ammo){reload(a);return;}a.ammo--;a.cooldown=w.interval;float angle=std::atan2(d.x,d.z)+(rnd()-.5f)*w.spread*(i?4.f:1.f);d={std::sin(angle),std::cos(angle)};if(i==0)kick=std::min(.065f,kick+.011f);float best=rayWall(a.p,d,65.f);int hit=-1;bool head=false;for(int j=0;j<10;j++){auto&b=f[j];if(b.team==a.team||b.hp<=0)continue;V dif=b.p-a.p;float t=dot(dif,d);float side=len(dif-d*t);if(t>.1f&&t<best&&side<.42f){float h=(i==0?eye:1.5f)+vertical*t;if(h<.18f||h>1.86f)continue;best=t;hit=j;head=h>1.56f&&side<.22f;}}if(hit>=0)damage(i,hit,w.damage*(head?2:1));}
void buildMap(){
 Vector3 stone(.62f,.60f,.55f),steel(.27f,.32f,.36f),sand(.47f,.43f,.36f),wood(.43f,.31f,.19f);
 box(0,-.2f,0,56,.4f,56,sand,"concrete.jpg");
 for(int s:{-1,1}){box(s*27.5f,2,0,1,4,56,stone,"concrete.jpg",true);box(0,2,s*27.5f,56,4,1,stone,"concrete.jpg",true);}
 for(int sx:{-1,1})for(int sz:{-1,1}){
  box(sx*12,2.3f,sz*12,9,4.6f,12,stone,"concrete.jpg",true);
  box(sx*12,4.7f,sz*12,9.5f,.24f,12.5f,steel);
  for(int a=-2;a<=2;a++){box(sx*12+a*1.7f,3.1f,sz*5.94f,.9f,.7f,.08f,steel);box(sx*12+a*1.7f,2.68f,sz*5.86f,1.04f,.09f,.18f,wood);}
  for(int j=0;j<4;j++){float z=sz*(9+j*2.4f);box(sx*7.45f,2.8f,z,.18f,3.6f,.24f,steel);}
 }
 for(int s:{-1,1}){
  box(0,1.8f,s*10,4,3.6f,2,stone,"concrete.jpg",true);
  box(s*21,1.5f,s*4,3,3,5,steel,nullptr,true);
  for(int j=0;j<5;j++)box(s*21,1.5f,s*4-2+j,.08f,2.8f,.05f,wood);
  box(s*12,.015f,0,5,.03f,5,s>0?Vector3(.65f,.29f,.11f):Vector3(.19f,.40f,.55f));
  for(int n=0;n<3;n++){float x=s*12+(n-1)*2.6f,z=s*2.9f;box(x,.62f,z,1.45f,1.24f,1.45f,wood,nullptr,true);for(int k:{-1,1})box(x+k*.64f,.65f,z, .10f,1.3f,1.5f,steel);}
 }
 for(int z=-24;z<=24;z+=4){box(0,.011f,z,.09f,.022f,1.6f,Vector3(.63f,.56f,.28f));}
 if(exists("crate/wooden_crate_01.gltf")){for(int s:{-1,1}){auto*m=new Model(&world);if(m->loadGLTF("crate/wooden_crate_01.gltf")){m->setPosition(s*4,0,s*5);m->setScale(1.f);}}}
 for(int i=0;i<N*N;i++)grid[i]=!blocked(gridPos(i),.65f);
 bomb=box(0,.16f,0,.45f,.3f,.35f,Vector3(.86f,.24f,.08f));bomb->setVisible(false);
}
void body(Fighter&a){a.root=new Object(&world);Vector3 cloth=a.team?Vector3(.55f,.35f,.20f):Vector3(.19f,.32f,.44f);Vector3 dark(.12f,.15f,.17f);auto part=[&](float x,float y,float z,float w,float h,float d,Vector3 c){auto*s=box(0,0,0,w,h,d,c);a.root->addChild(s);s->setPosition(x,y,z);return s;};part(0,1.18f,0,.52f,.65f,.30f,cloth);part(0,1.22f,.13f,.46f,.48f,.14f,dark);a.head=new Shape(&world);a.head->createSphere(.21f,12,8);a.head->setColor(.22f,.25f,.24f);a.root->addChild(a.head);a.head->setPosition(0,1.68f,0);part(0,1.64f,.17f,.31f,.12f,.09f,Vector3(.06f,.08f,.09f));for(int s:{-1,1}){part(s*.35f,1.25f,.11f,.17f,.46f,.19f,cloth);part(s*.13f,.13f,.07f,.23f,.22f,.34f,dark);}a.leg1=part(-.14f,.58f,0,.23f,.72f,.25f,cloth);a.leg2=part(.14f,.58f,0,.23f,.72f,.25f,cloth);part(.21f,1.16f,.46f,.14f,.17f,.62f,dark);}
void buildGun(){auto p=[&](float x,float y,float z,float w,float h,float d,Vector3 col){auto*s=box(0,0,0,w,h,d,col);s->setCastShadows(false);gun.push_back(s);gunOffsets.emplace_back(x,y,z);};Vector3 black(.12f,.14f,.15f),grey(.25f,.28f,.29f),tan(.35f,.29f,.22f);p(.23f,-.22f,.51f,.13f,.16f,.35f,black);p(.23f,-.14f,.61f,.11f,.055f,.41f,grey);p(.23f,-.25f,.83f,.085f,.075f,.32f,grey);p(.23f,-.34f,.51f,.09f,.21f,.13f,black);p(.23f,-.20f,.32f,.12f,.13f,.25f,tan);p(.23f,-.095f,.61f,.045f,.05f,.06f,black);p(.23f,-.095f,.83f,.04f,.05f,.045f,black);p(.34f,-.34f,.40f,.20f,.16f,.32f,tan);p(.08f,-.33f,.76f,.19f,.15f,.29f,tan);}
void resetRound(){roundNo++;phase=0;phaseTime=10;clockTime=105;planted=false;fuse=0;hold=0;botHold=0;winner=-1;bomb->setVisible(false);yaw=0;pitch=0;eye=1.65f;vy=0;kick=0;for(int i=0;i<10;i++){auto&a=f[i];a.team=i>=5;a.hp=100;a.armor=0;a.p={float((i%5)-2)*2.1f,a.team?20.f:-20.f};a.cooldown=a.think=a.reloading=0;a.target=-1;a.path.clear();a.wp=0;equip(a,0);if(i&&a.money>=2700){a.money-=2700;equip(a,2);}else if(i&&a.money>=1200){a.money-=1200;equip(a,1);}if(i&&a.money>=650){a.money-=650;a.armor=100;}}message="BUY PHASE";}
void endRound(int t){if(phase==2)return;winner=t;score[t]++;for(auto&a:f)a.money=std::min(16000,a.money+(a.team==t?3250:2200));phase=2;phaseTime=6;message=t?"RAIDERS WIN":"WARDENS WIN";}
void buy(int w){auto&a=f[0];if(phase!=0||a.weapon==w||a.money<weapons[w].price)return;a.money-=weapons[w].price;equip(a,w);}
void labels(){top.setText("BREACHPOINT   |   WARDENS "+std::to_string(score[0])+"  :  "+std::to_string(score[1])+" RAIDERS   |   ROUND "+std::to_string(roundNo)+"   "+std::to_string(int(phase==1?(planted?fuse:clockTime):phaseTime))+"s");auto&a=f[0];bottom.setText("HP "+std::to_string(a.hp)+"   ARM "+std::to_string(a.armor)+"    $"+std::to_string(a.money)+"     "+weapons[a.weapon].name+"    "+std::to_string(a.ammo)+" / "+std::to_string(a.reserve));hint.setText(paused?"PAUSED | ESC resume":phase==0?"BUY | 1 P9   2 SMG $1200   3 Rifle $2700   4 Armor $650":phase==2?"NEXT ROUND":a.hp==0?"ELIMINATED | spectating":planted?"DEVICE ACTIVE | Hold E near site to defuse":"WASD MOVE | SHIFT WALK | R RELOAD | E INTERACT");feed.setText(message);}
void update(){
 float dt=std::min(.04f,Engine::getDeltatime());if(paused)return;auto&a=f[0];kick=std::max(0.f,kick-dt*.15f);
 if(phase==0){phaseTime-=dt;if(phaseTime<=0){phase=1;message="ROUND LIVE";}}
 else if(phase==2){phaseTime-=dt;if(phaseTime<=0){if(score[0]>=8||score[1]>=8){score[0]=score[1]=0;roundNo=0;for(auto&b:f)b.money=800;}resetRound();}}
 else{clockTime-=dt;if(planted)fuse-=dt;if((!planted&&clockTime<=0))endRound(0);if(planted&&fuse<=0)endRound(1);}
 for(auto&b:f){b.cooldown=std::max(0.f,b.cooldown-dt);if(b.reloading>0){b.reloading-=dt;if(b.reloading<=0){int n=std::min(weapons[b.weapon].mag-b.ammo,b.reserve);b.ammo+=n;b.reserve-=n;}}}
 V dir={std::sin(yaw),std::cos(yaw)},right={std::cos(yaw),-std::sin(yaw)};
 if(phase==1&&a.hp>0){V d=dir*float(Input::isKeyPressed(D_KEY_W)-Input::isKeyPressed(D_KEY_S))+right*float(Input::isKeyPressed(D_KEY_D)-Input::isKeyPressed(D_KEY_A));float speed=Input::isKeyPressed(D_KEY_LEFT_SHIFT)?2.0f:4.5f;if(Input::isKeyPressed(D_KEY_LEFT_CONTROL))speed=1.8f;if(len(d)>.01f)move(a,norm(d)*(speed*dt));if(Input::isKeyPressed(D_KEY_SPACE)&&eye<=1.66f)vy=4.4f;vy-=dt*14;eye=std::max(1.65f,eye+vy*dt);if(eye<=1.65f)vy=0;if(Input::isKeyPressed(D_KEY_LEFT_CONTROL)&&vy==0)eye=1.2f;else if(eye<1.65f)eye=1.65f;
 if(Input::isMousePressed(D_MOUSE_BUTTON_LEFT))shoot(0,dir,std::tan(pitch+kick));if(Input::isKeyPressed(D_KEY_R))reload(a);
 if(planted&&len(a.p-bombPos)<2.3f&&Input::isKeyPressed(D_KEY_E)){hold+=dt;if(hold>4.f)endRound(0);}else hold=0;
 }
 if(phase==1){for(int i=1;i<10;i++){auto&b=f[i];if(!b.hp)continue;int enemy=-1;float dist=35;for(int j=0;j<10;j++)if(f[j].hp&&f[j].team!=b.team){float l=len(f[j].p-b.p);if(l<dist&&visible(b.p,f[j].p)){dist=l;enemy=j;}}
 V goal=b.team?sites[i%2]:(planted?bombPos:sites[i%2]);if(b.team&&planted)goal=bombPos+V{float(i%3-1)*3,4};if(enemy>=0){b.target=enemy;V d=norm(f[enemy].p-b.p);if(dist>13)move(b,d*(2.6f*dt));else if(dist<4)move(b,d*(-1.3f*dt));if(b.cooldown<=0&&rnd()<dt*5.5f)shoot(i,d,0);if(!b.ammo)reload(b);}
 else{b.target=-1;b.think-=dt;if(b.think<=0){pathfind(b,goal);b.think=.8f+rnd()*.6f;}if(b.wp<b.path.size()){V d=b.path[b.wp]-b.p;if(len(d)<.45f)b.wp++;else move(b,norm(d)*(2.9f*dt));}}
 if(b.team&&!planted&&len(b.p-goal)<1.6f&&clockTime<95){planted=true;fuse=35;bombPos=goal;bomb->setPosition(goal.x,.17f,goal.z);bomb->setVisible(true);message="DEVICE PLANTED";}
 if(!b.team&&planted&&len(b.p-bombPos)<1.6f&&enemy<0){botHold+=dt*.35f;if(botHold>4.f)endRound(0);}
 }int live[2]={0,0};for(auto&b:f)if(b.hp)live[b.team]++;if(!live[0])endRound(1);else if(!live[1]&&!planted)endRound(0);}
 for(int i=1;i<10;i++){auto&b=f[i];b.root->setVisible(b.hp>0);b.root->setPosition(b.p.x,0,b.p.z);V face=b.target>=0?f[b.target].p-b.p:b.wp<b.path.size()?b.path[b.wp]-b.p:V{0,b.team?-1.f:1.f};b.root->setRotation(0,std::atan2(face.x,face.z)*180/PI,0);b.stride+=dt*7;float angle=b.target<0?std::sin(b.stride)*22:0;b.leg1->setRotation(angle,0,0);b.leg2->setRotation(-angle,0,0);}
 V pos=a.p;float height=eye;if(!a.hp){for(int i=1;i<5;i++)if(f[i].hp){pos=f[i].p-dir*3;height=3;break;}}
 cam.setPosition(pos.x,height,pos.z);cam.setTarget(pos.x+dir.x*std::cos(pitch+kick),height+std::sin(pitch+kick),pos.z+dir.z*std::cos(pitch+kick));
 for(size_t i=0;i<gun.size();i++){auto o=gunOffsets[i];gun[i]->setVisible(a.hp>0);gun[i]->setPosition(pos.x+right.x*o.x+dir.x*o.z,height+o.y+std::sin(pitch)*o.z-kick,pos.z+right.z*o.x+dir.z*o.z);gun[i]->setRotation(-pitch*180/PI,yaw*180/PI,0);}
 hudTime+=dt;if(hudTime>.12f){hudTime=0;labels();}
}
}
DORIAX_INIT void init(){
 std::puts("Breachpoint: game init");
 Engine::setUseDegrees(true);Engine::setCanvasSize(1280,720);Engine::setScalingMode(Scaling::FITWIDTH);
 world.setBackgroundColor(.43f,.59f,.71f);world.setGlobalIllumination(.65f);world.setGTAOEnabled(false);world.setSSREnabled(false);
 sun.setType(LightType::DIRECTIONAL);sun.setDirection(-.55f,-.85f,.35f);sun.setColor(1,.91f,.76f);sun.setIntensity(2.0f);sun.setShadows(true);sun.setShadowMapSize(1024);sun.setNumCascades(2);
 cam.setPerspective(70,1280.f/720,.06f,100);cam.setAutoResize(true);world.setCamera(&cam);
 Engine::setScene(&world);Engine::addSceneLayer(&hud);
 auto label=[](Text&t,int size,float x,float y){t.setFontSize(size);t.setColor(.95f,.97f,1);t.setPosition(x,y);};
 label(top,22,22,20);label(bottom,25,22,650);label(hint,17,22,685);label(feed,18,22,55);label(cross,26,632,343);cross.setText("+");
 std::puts("Breachpoint: map init");buildMap();std::puts("Breachpoint: bot init");for(int i=1;i<10;i++){f[i].team=i>=5;body(f[i]);}buildGun();resetRound();labels();std::puts("Breachpoint: scene ready");
 Engine::onViewLoaded.add("capture",[]{std::puts("Breachpoint: graphics ready");if(!std::getenv("BREACHPOINT_SMOKE"))Engine::setMouseMode(MouseMode::CAPTURED);});
 Engine::onMouseMove.add("look",[](float x,float y,int){static float px=x,py=y;float dx=x-px,dy=y-py;px=x;py=y;if(!paused&&Engine::getMouseMode()==MouseMode::CAPTURED){yaw+=clampf(dx,-100.f,100.f)*.0022f;pitch=clampf(pitch-clampf(dy,-100.f,100.f)*.0022f,-1.25f,1.25f);}});
 Engine::onKeyDown.add("keys",[](int key,bool repeat,int){if(repeat)return;if(key==D_KEY_ESCAPE){paused=!paused;Engine::setMouseMode(paused?MouseMode::NORMAL:MouseMode::CAPTURED);labels();}if(key==D_KEY_1)buy(0);if(key==D_KEY_2)buy(1);if(key==D_KEY_3)buy(2);if(key==D_KEY_4&&phase==0&&f[0].money>=650&&!f[0].armor){f[0].money-=650;f[0].armor=100;}});
 Engine::onUpdate.add("game",update);
 Engine::onDraw.add("startup-check",[]{static int frames=0;if(++frames==30){std::puts("Breachpoint: 30 frames reached");std::fflush(stdout);}});
}
