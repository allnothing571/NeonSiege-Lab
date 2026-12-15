#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include "core/GameplayProfile.h"
#include "core/LineOfSight.h"
#include "core/MapCatalog.h"
#include "core/ReplayTape.h"
#include "core/RogueliteBossEncounter.h"
#include "core/Simulation.h"
#include "sdl/AssetManager.h"
#include "sdl/RogueliteVisuals.h"
#include "sdl/SdlAssetCatalog.h"
#include "roguelite_test_support.h"

namespace {
using namespace neon;
constexpr float step = 1.0f/60.0f;
Vec2 center(Rect r) { return {r.x+r.w/2,r.y+r.h/2}; }
double dist(Vec2 a,Vec2 b){return std::hypot(a.x-b.x,a.y-b.y);}
int count(const std::vector<GameEvent>& events,GameEventType type){
    return static_cast<int>(std::count_if(events.begin(),events.end(),[&](const auto& e){return e.type==type;}));
}
struct ModuleRun {
    GameplayConfig config=makeProductionGameplayConfig(GameplayRuleset::Roguelite,RogueliteContentVersion::Extended);
    Rect world{0,0,1200,1000}, player{580,480,48,48};
    std::vector<Obstacle> obstacles;
    std::vector<Enemy> enemies;
    RogueliteBossEncounter system;
    EntityId next=2;
    std::vector<GameEvent> events;
    std::vector<BossDamageAttempt> attempts;
    ModuleRun(){system.begin(world,player,obstacles,enemies,config); drain();}
    Enemy* boss(){for(auto& e:enemies)if(e.kind()==EnemyKind::Boss)return &e;return nullptr;}
    void drain(){const auto es=system.takeEvents();events.insert(events.end(),es.begin(),es.end());
        const auto as=system.takeAttempts();attempts.insert(attempts.end(),as.begin(),as.end());}
    void safe(float dt){
        system.advanceSafe(dt,world,player,obstacles,enemies,config,[&](const BossSpawnRequest& r){
            const EntityId id=next++;
            enemies.emplace_back(Vec2{r.bounds.x,r.bounds.y},r.bounds.w,r.boss?55.0f:70.0f,
                r.boss?840:(r.kind==EnemyKind::Shooter?28:42),r.kind,180,320,0.6f,1.2f,id);return id;});drain();
    }
    void tick(float dt=step){
        if(auto* e=boss())if(e->isAlive())system.advanceActor(*e,dt,player,player,world,obstacles);
        drain();system.advanceBullets(dt,world,obstacles,player);drain();
        system.checkRage(boss());drain();
        if(auto* e=boss())if(!e->isAlive())system.bossDied();
        enemies.erase(std::remove_if(enemies.begin(),enemies.end(),[](const Enemy& e){return !e.isAlive();}),enemies.end());
        system.commitVolley(next);drain();safe(dt);
    }
    bool emerge(){for(int i=0;i<160 && system.snapshot().phase!=BossEncounterPhase::Active;++i)safe(step);
        const bool ready=boss()!=nullptr && system.snapshot().phase==BossEncounterPhase::Active;
        CHECK_TRUE("module preparation reaches Active",ready);return ready;}
    void nearBoss(){if(auto* e=boss()){const Vec2 c=e->center();
        player={std::clamp(c.x+100.0f,24.0f,world.w-24)-24,std::clamp(c.y+100.0f,24.0f,world.h-24)-24,48,48};}}
    void audit(){const auto s=system.snapshot();
        CHECK_EQ("allocated members conserved",s.allocated,s.pending+s.spawned+s.cancelledRage+s.cancelledDeath+s.cancelledAbandon+s.forfeited);
        CHECK_TRUE("live plus reserved bullets bounded",s.projectiles.size()+static_cast<std::size_t>(s.reservedBullets)<=48);
        CHECK_TRUE("live plus pending minions bounded",s.liveMinions+s.pending<=24);
    }
};
void checkTuningAndIsolation(){
    GameplayConfig c;CHECK_FALSE("Legacy no Boss",bossEncounterEnabled(c));
    c.rogueliteContentVersion=RogueliteContentVersion::Extended;CHECK_FALSE("Legacy Extended no Boss",bossEncounterEnabled(c));
    c.ruleset=GameplayRuleset::Roguelite;c.rogueliteContentVersion=RogueliteContentVersion::Original;
    CHECK_FALSE("Original final ten no Boss",bossEncounterEnabled(c));
    c.rogueliteContentVersion=RogueliteContentVersion::Extended;CHECK_TRUE("Extended final ten enables Boss",bossEncounterEnabled(c));
    CHECK_EQ("default Boss health",840,bastionHealth(c));c.maximumWaves=9;CHECK_FALSE("short run no Boss",bossEncounterEnabled(c));
    CHECK_TRUE("40 percent exact (336 of 840)",bossRageThreshold(336,840));CHECK_FALSE("above 40 percent",bossRageThreshold(337,840));
    CHECK_TRUE("below 40 percent",bossRageThreshold(252,840));
    CHECK_FALSE("lethal hit no rage",bossRageThreshold(0,840));
}
void checkRicochetFreeAndFinalLife(){
    BossProjectile p;p.center={100,100};p.direction={1,0};p.age=5.95;
    const auto r=advanceRicochet(p,0.1f,{0,0,1000,1000},{},{108,98,4,4});
    CHECK_TRUE("final partial life can hit",r.playerContact);CHECK_TRUE("final life consumed",p.consumed);
    BossProjectile q;q.center={100,100};q.age=5.95;
    advanceRicochet(q,0.1f,{0,0,1000,1000},{},{500,500,4,4});
    CHECK_NEAR("final travel only ten pixels",110,q.center.x);CHECK_TRUE("expiry after travel",q.consumed);
}
void checkRicochetThreeThenFourth(){
    BossProjectile p;p.center={50,50};p.direction={1,0};const Rect world{0,0,100,100};
    for(int expected=1;expected<=3;++expected){
        advanceRicochet(p,expected==1?0.23f:0.44f,world,{}, {300,300,10,10});
        CHECK_EQ("one more reflection",expected,p.reflections);CHECK_FALSE("third reflection still alive",p.consumed);
        CHECK_TRUE("reflection stays inside",p.bounds().x>=0 && p.bounds().x+p.bounds().w<=100);
    }
    advanceRicochet(p,0.44f,world,{}, {300,300,10,10});
    CHECK_TRUE("fourth contact destroys",p.consumed);CHECK_EQ("only three actual reflections",3,p.reflections);
}
void checkCornerAndDuplicateNormals(){
    BossProjectile p;p.center={50,50};const float v=static_cast<float>(std::sqrt(0.5));p.direction={v,v};
    advanceRicochet(p,0.4f,{0,0,100,100},{},{300,300,8,8});
    CHECK_EQ("corner counts once",1,p.reflections);CHECK_TRUE("both axes reflected",p.direction.x<0 && p.direction.y<0);
    const auto wall=ricochetWall({50,50},{1,0},{0,0,100,100},{Obstacle{{100,0,10,100}}});
    CHECK_TRUE("coincident vertical surfaces only x",wall.x && !wall.y);
}
void checkNoTunnellingAndInvalidStart(){
    BossProjectile p;p.center={30,50};
    const auto result=advanceRicochet(p,0.5f,{0,0,300,300},{Obstacle{{80,0,1,300}}},{100,40,20,20});
    CHECK_FALSE("player behind thin wall not hit",result.playerContact);CHECK_EQ("thin wall reflected once",1,p.reflections);
    BossProjectile bad;bad.center={80,50};
    CHECK_TRUE("starting inside wall invalid",advanceRicochet(bad,step,{0,0,300,300},{Obstacle{{80,0,1,300}}},{70,40,20,20}).invalidStart);
    CHECK_TRUE("invalid bullet consumed",bad.consumed);
    BossProjectile nan;nan.direction.x=std::numeric_limits<float>::quiet_NaN();
    CHECK_TRUE("NaN rejected",advanceRicochet(nan,step,{0,0,300,300},{},{0,0,20,20}).invalidStart);
}
void checkOpenBoundariesAndZeroLength(){
    CHECK_NEAR("strict zero overlap contact",0,segmentOpenBoxContact({10,10},{10,10},{10,10},2,2));
    CHECK_TRUE("endpoint only no damage",segmentOpenBoxContact({0,10},{8,10},{10,10},2,2)<0);
    CHECK_TRUE("face graze no damage",segmentOpenBoxContact({0,8},{20,8},{10,10},2,2)<0);
    BossProjectile p;p.center={94,50};
    const auto r=advanceRicochet(p,step,{0,0,100,100},{},{93,49,2,2});
    CHECK_TRUE("zero committed overlap still hits",r.playerContact);CHECK_EQ("no wall bounce before overlap",0,p.reflections);
}
void checkRingOpenBandAndCover(){
    CHECK_TRUE("inside band hits",bossRingContact({100,100},20,40,{128,98,4,4},{}));
    CHECK_FALSE("outer boundary only safe",bossRingContact({100,100},20,40,{140,98,4,4},{}));
    CHECK_FALSE("covered band harmless",bossRingContact({100,100},20,60,{140,98,4,4},{Obstacle{{120,90,5,20}}}));
    CHECK_TRUE("large radius increment cannot tunnel",bossRingContact({100,100},4,240,{180,98,4,4},{}));
}
void checkPlacementAndEmerging(){
    ModuleRun m;for(int i=0;i<89;++i)m.safe(step);
    CHECK_TRUE("marker not targetable",m.enemies.empty());m.safe(step);
    CHECK_TRUE("one Boss spawned",m.boss()!=nullptr);if(!m.boss())return;
    CHECK_EQ("one spawn event",1,count(m.events,GameEventType::BossSpawned));
    CHECK_TRUE("Emerging no attack",m.system.snapshot().phase==BossEncounterPhase::Emerging);
    for(int i=0;i<59;++i)m.tick();CHECK_TRUE("Emerging whole second",m.system.snapshot().phase==BossEncounterPhase::Emerging);
    CHECK_TRUE("no Emerging damage attempts",m.attempts.empty());m.tick();
    CHECK_TRUE("Active follows Emerging",m.system.snapshot().phase==BossEncounterPhase::Active);
}
void checkMarkerRevalidationAndFault(){
    ModuleRun m;const Rect spot=m.system.snapshot().marker;m.player=spot;
    m.safe(1.5f);CHECK_TRUE("unsafe marker relocates without spawn",m.enemies.empty());
    CHECK_EQ("relocation counted",1,m.system.snapshot().placementRelocations);
    ModuleRun impossible;impossible.obstacles={Obstacle{impossible.world}};
    for(int i=0;i<5;++i)impossible.safe(1.5f);
    CHECK_TRUE("bounded failure reaches Fault",impossible.system.snapshot().phase==BossEncounterPhase::Fault);
    CHECK_EQ("one visible failure event",1,count(impossible.events,GameEventType::BossPlacementFailed));
}
void checkPlacementAllPresetSamples(){
    const auto config=makeProductionGameplayConfig(GameplayRuleset::Roguelite,RogueliteContentVersion::Extended);
    int verified=0;
    const auto overlap=[](Rect a,Rect b){return a.x<b.x+b.w && a.x+a.w>b.x && a.y<b.y+b.h && a.y+a.h>b.y;};
    for(const auto& map:presetMaps()){
        std::vector<Obstacle> obstacles;for(Rect r:map.obstacleBounds)obstacles.emplace_back(r);
        for(Vec2 position:{map.playerStartPosition,Vec2{4,4},Vec2{1228,4},Vec2{4,668},Vec2{1228,668}}){
            const Rect player{position.x,position.y,48,48};bool playerLegal=true;
            for(const auto& o:obstacles)if(overlap(player,o.bounds()))playerLegal=false;
            if(!playerLegal)continue;
            RogueliteBossEncounter system;const std::vector<Enemy> empty;
            system.begin(config.worldBounds,player,obstacles,empty,config);bool spawned=false;
            system.advanceSafe(1.5f,config.worldBounds,player,obstacles,empty,config,[&](const BossSpawnRequest& request){
                const Rect b=request.bounds;CHECK_TRUE("preset Boss bounds inside world",b.x>=0 && b.y>=0 && b.x+b.w<=1280 && b.y+b.h<=720);
                CHECK_NEAR("preset Boss body width",BossTuning::body,b.w);CHECK_NEAR("preset Boss body height",BossTuning::body,b.h);
                CHECK_NEAR("Boss body is 72 px",72,b.w);
                for(const auto& o:obstacles)CHECK_FALSE("preset spawn clears obstacle",overlap(b,o.bounds()));
                CHECK_FALSE("preset spawn respects 96px player margin",overlap(b,{player.x-96,player.y-96,player.w+192,player.h+192}));
                spawned=true;return EntityId{2};});
            CHECK_TRUE("sampled preset position admits Boss",spawned);++verified;
        }
    }
    CHECK_TRUE("all preset maps contributed multiple legal samples",verified>=static_cast<int>(presetMaps().size())*2);
}
void checkFullVolleyAndTimeSteps(){
    for(float dt:{step,0.1f,0.25f}){
        ModuleRun m;if(!m.emerge())return;bool seen=false;
        for(int i=0;i<1600 && !seen;++i){m.nearBoss();m.tick(dt);m.audit();seen=count(m.events,GameEventType::EnemyShot)>0;}
        CHECK_TRUE("Nova reached for each dt",seen);if(!seen)continue;
        CHECK_EQ("full first volley exactly twelve events",12,count(m.events,GameEventType::EnemyShot));
        const auto s=m.system.snapshot();CHECK_EQ("twelve live newborn bullets",12,static_cast<int>(s.projectiles.size()));
        for(int i=0;i<12;++i){const auto& p=s.projectiles[static_cast<std::size_t>(i)];
            CHECK_NEAR("new bullets do not age",0,p.age);CHECK_NEAR("born at release x",s.ringOrigin.x,p.center.x);
            CHECK_NEAR("born at release y",s.ringOrigin.y,p.center.y);
            CHECK_NEAR("release equals windup preview x",s.origin.x,s.ringOrigin.x);CHECK_NEAR("release equals windup preview y",s.origin.y,s.ringOrigin.y);
            CHECK_NEAR("orientation x",std::cos(i*3.141592653589793/6),p.direction.x);
            CHECK_NEAR("orientation y",std::sin(i*3.141592653589793/6),p.direction.y);}
        for(int i=0;i<100 && m.system.snapshot().attack==BossAttackPhase::Nova;++i)m.tick(dt);
        CHECK_TRUE("radius cap finishes Active",m.system.snapshot().attack!=BossAttackPhase::Nova);
    }
}
void checkCallsAndRageConservation(){
    ModuleRun m;if(!m.emerge())return;
    for(int i=0;i<600 && m.system.snapshot().spawned<3;++i){m.tick();m.audit();}
    CHECK_EQ("first Call allocates three",3,m.system.snapshot().allocated);CHECK_EQ("first Call spawns three",3,m.system.snapshot().spawned);
    int chasers=0,shooters=0;for(const auto& e:m.enemies){chasers+=e.kind()==EnemyKind::Chaser;shooters+=e.kind()==EnemyKind::Shooter;}
    CHECK_EQ("Call two chasers",2,chasers);CHECK_EQ("Call one shooter",1,shooters);
    m.boss()->takeDamage(588);m.system.checkRage(m.boss());m.drain();
    CHECK_EQ("rage triggered exactly once",1,count(m.events,GameEventType::BossRageTriggered));
    CHECK_EQ("rage nine reserved",12,m.system.snapshot().allocated);
    for(int i=0;i<1200 && !m.system.snapshot().enraged;++i){m.tick();m.audit();}
    CHECK_TRUE("enraged loop reached",m.system.snapshot().enraged);
    for(int i=0;i<600;++i){m.tick();m.audit();}
    CHECK_EQ("no allocations after rage",12,m.system.snapshot().allocated);
    CHECK_EQ("rage event not repeated",1,count(m.events,GameEventType::BossRageTriggered));
    int rageC=0,rageS=0;for(const auto& e:m.events)if(e.type==GameEventType::BossMinionSpawned && e.value>=200){
        if(e.value<206)++rageC;else ++rageS;}
    CHECK_EQ("rage six chasers",6,rageC);CHECK_EQ("rage three shooters",3,rageS);
}
void checkPendingCallCancellationAndLethalRage(){
    ModuleRun m;if(!m.emerge())return;
    for(int i=0;i<180 && m.system.snapshot().attack!=BossAttackPhase::CallWindup;++i){m.nearBoss();m.tick();}
    CHECK_TRUE("Call windup prepared",m.system.snapshot().attack==BossAttackPhase::CallWindup);
    m.boss()->takeDamage(588);m.system.checkRage(m.boss());m.drain();m.audit();
    CHECK_EQ("three normal reservations cancelled",3,m.system.snapshot().cancelledRage);
    CHECK_EQ("normal cancellation events",3,count(m.events,GameEventType::BossMinionCancelled));
    CHECK_TRUE("Call interrupted without a Roar/Rally stop",m.system.snapshot().phase==BossEncounterPhase::Active &&
        m.system.snapshot().attack==BossAttackPhase::Stalk && m.system.snapshot().enraged);
    ModuleRun dead;if(!dead.emerge())return;dead.boss()->takeDamage(840);dead.system.checkRage(dead.boss());dead.drain();
    CHECK_EQ("direct lethal creates no rage",0,count(dead.events,GameEventType::BossRageTriggered));
}
void checkAbandonDeathAndCompletion(){
    ModuleRun m;if(!m.emerge())return;
    for(int i=0;i<180 && m.system.snapshot().allocated==0;++i){m.nearBoss();m.tick();}
    m.system.abandon();m.drain();m.audit();CHECK_EQ("abandon cancels, not forfeits",3,m.system.snapshot().cancelledAbandon);
    CHECK_EQ("abandon no forfeit",0,count(m.events,GameEventType::BossMinionForfeited));
    ModuleRun clean;if(!clean.emerge())return;clean.system.bossDied();clean.drain();
    CHECK_FALSE("living minions block completion",clean.system.completeIfReady(1));
    CHECK_TRUE("zero living completes",clean.system.completeIfReady(0));
    CHECK_FALSE("completion one time",clean.system.completeIfReady(0));
    clean.drain();CHECK_EQ("one completion event",1,count(clean.events,GameEventType::BossEncounterCompleted));
    clean.system.reset();CHECK_FALSE("reset inactive",clean.system.started());
}
void checkPlacementForfeitsVisible(){
    ModuleRun m;if(!m.emerge())return;
    for(int i=0;i<180 && m.system.snapshot().attack!=BossAttackPhase::CallWindup;++i){m.nearBoss();m.tick();}
    m.obstacles={Obstacle{m.world}};
    // The placement scheduler is public production behavior. Advance actor first
    // until Call commits markers; blocked placement then exhausts full warnings.
    for(int i=0;i<360;++i){m.tick();m.audit();}
    CHECK_EQ("three members forfeited",3,m.system.snapshot().forfeited);
    CHECK_TRUE("persistent degradation visible",m.system.snapshot().degraded);
    CHECK_EQ("each failed member event once",3,count(m.events,GameEventType::BossMinionForfeited));
}
void checkBoundedStress(){
    ModuleRun m;if(!m.emerge())return;
    for(int i=0;i<60*180;++i){m.nearBoss();m.tick();m.audit();}
    const auto s=m.system.snapshot();CHECK_TRUE("cumulative normal allocation bounded",s.allocated<=60);
    CHECK_TRUE("live-cap deferrals visible",s.summonsDeferred>0);
    std::fprintf(stderr,"  Boss stress: live=%d pending=%d allocated=%d bullets=%zu deferred=%d/%d\n",
        s.liveMinions,s.pending,s.allocated,s.projectiles.size(),s.summonsDeferred,s.volleyDeferred);
}
void checkOldVolleySurvivesNextRelease(){
    ModuleRun m;if(!m.emerge())return;std::vector<EntityId> first;bool second=false;
    for(int i=0;i<2400 && !second;++i){m.nearBoss();m.tick();m.audit();
        const auto s=m.system.snapshot();
        if(s.novaIndex==1 && first.empty())for(const auto& p:s.projectiles)first.push_back(p.id);
        if(s.novaIndex==2){
            second=true;int old=0,newborn=0;
            for(const auto& p:s.projectiles){old+=std::find(first.begin(),first.end(),p.id)!=first.end();newborn+=p.novaIndex==1 && p.age==0;}
            CHECK_TRUE("old volley not cleared at next release",old>0);CHECK_EQ("next volley complete",12,newborn);
        }
    }
    CHECK_TRUE("two volleys really released",second);
}
void checkRamSingleAttemptAndRecovery(){
    ModuleRun m;if(!m.emerge())return;
    // Place the target to the right of the Boss, admissible for Ram but outside
    // Nova; keep it stationary for the entire locked attack.
    bool ram=false;
    for(int i=0;i<1200 && !ram;++i){
        if(auto* b=m.boss())m.player={b->center().x+280-24,b->center().y-24,48,48};
        m.tick();ram=m.system.snapshot().attack==BossAttackPhase::Ram;
    }
    CHECK_TRUE("Ram prepared",ram);if(!ram)return;
    const std::size_t start=m.attempts.size();const Vec2 direction=m.system.snapshot().direction;
    for(int i=0;i<240;++i){m.tick();const auto s=m.system.snapshot();
        if(s.attack==BossAttackPhase::Stalk)break;
        CHECK_NEAR("Ram direction x locked",direction.x,s.direction.x);CHECK_NEAR("Ram direction y locked",direction.y,s.direction.y);}
    int hits=0;for(std::size_t i=start;i<m.attempts.size();++i)hits+=m.attempts[i].damage==24;
    CHECK_EQ("one Ram attempt through recovery",1,hits);
}
void checkOrdinaryOrphanBullets(){
    std::vector<Enemy> shooters;std::vector<Projectile> bullets;EntityId next=100;
    const auto spawnShooter=[&](){shooters.emplace_back(Vec2{100,100},32,70,28,EnemyKind::Shooter,180,320,0.6f,1.2f,next++);};
    for(int i=0;i<15;++i)spawnShooter();bool orphanSeen=false;
    for(int tick=0;tick<300;++tick){
        if(tick==120){for(auto& e:shooters)e.takeDamage(28);for(int i=0;i<4;++i)spawnShooter();
            orphanSeen=!bullets.empty();}
        for(auto& e:shooters)if(e.isAlive() && e.updateShooterAttack(true,step))
            bullets.emplace_back(e.center(),Vec2{1,0},10,240,ProjectileFaction::Enemy,14,5,next++);
        for(auto& p:bullets)p.update(step);
        bullets.erase(std::remove_if(bullets.begin(),bullets.end(),[](const auto& p){return p.isConsumed();}),bullets.end());
        CHECK_TRUE("19 possible owners within five-second window bound",bullets.size()<=57);
    }
    CHECK_TRUE("dead shooters leave existing bullets",orphanSeen);
}
struct Driver {
    GameplayConfig config;
    Simulation sim;
    GameSnapshot last;
    std::vector<GameEvent> events, all;
    std::vector<PresentationEvent> shown;
    std::vector<PresentationEvent> allShown;
    std::vector<ReplayFrame> frames;
    explicit Driver(GameplayConfig c):config(c),sim(c),last(sim.snapshot()){sim.consumeEvents();sim.consumePresentationEvents();}
    void tick(InputCommand command){sim.step(command,step);last=sim.snapshot();events=sim.consumeEvents();shown=sim.consumePresentationEvents();
        all.insert(all.end(),events.begin(),events.end());allShown.insert(allShown.end(),shown.begin(),shown.end());frames.push_back({sim.tick(),command});}
    bool setMap(MapId map,std::uint32_t seed){const bool valid=sim.reset(map,seed);last=sim.snapshot();
        sim.consumeEvents();sim.consumePresentationEvents();events.clear();shown.clear();all.clear();allShown.clear();frames.clear();return valid;}
    InputCommand command(bool preserveBoss=false,bool kite=false) const {
        InputCommand c;const Vec2 pc=center(last.player.bounds);c.aimPosition=pc;
        if(last.state==GameState::UpgradeSelection){
            if(last.panelKind==UpgradePanelKind::RogueliteCore){for(int i=0;i<last.rogueliteOptionCount;++i)
                if(last.rogueliteOptions[static_cast<std::size_t>(i)].core==RogueliteCoreType::FocusFire)c.upgradeSelection=i;}
            else if(last.rogueliteOptionCount>0)c.upgradeSelection=0;return c;
        }
        const EnemySnapshot* nearest=nullptr;double best=std::numeric_limits<double>::infinity();
        std::vector<Obstacle> obstacles;for(const auto& o:last.obstacles)obstacles.emplace_back(o.bounds);
        const EnemySnapshot* protectedBoss=nullptr;
        if(preserveBoss)for(const auto& e:last.enemies)if(e.kind==EnemyKind::Boss && e.alive)protectedBoss=&e;
        for(const auto& e:last.enemies)if(e.alive && !(preserveBoss && e.kind==EnemyKind::Boss)){
            if(protectedBoss && segmentOpenBoxContact(pc,center(e.bounds),center(protectedBoss->bounds),
                protectedBoss->bounds.w*0.3+config.playerProjectileSize/2,
                protectedBoss->bounds.h*0.3+config.playerProjectileSize/2)>=0)continue;
            const double d=dist(pc,center(e.bounds));if(d<best && hasLineOfSight(pc,center(e.bounds),obstacles)){best=d;nearest=&e;}}
        if(nearest){c.aimPosition=center(nearest->bounds);c.fireHeld=true;}
        c.reloadPressed=last.player.ammoInMagazine==0 && !last.player.reloading;
        double movementBest=-std::numeric_limits<double>::infinity();
        for(int i=0;i<16;++i){const double angle=i*6.283185307179586/16;
            const Vec2 dir{static_cast<float>(std::cos(angle)),static_cast<float>(std::sin(angle))};
            const Vec2 candidate{pc.x+dir.x*config.playerSpeed*0.25f,pc.y+dir.y*config.playerSpeed*0.25f};
            const Rect body{candidate.x-24,candidate.y-24,48,48}, movement{candidate.x-18,candidate.y-18,36,36};
            bool legal=body.x>=config.worldBounds.x && body.y>=config.worldBounds.y &&
                body.x+48<=config.worldBounds.x+config.worldBounds.w && body.y+48<=config.worldBounds.y+config.worldBounds.h;
            for(const auto& o:obstacles)if(intersects(movement,o.bounds()))legal=false;
            if(!legal)continue;
            double score=0;
            if(kite){
                double minDistance=400;for(const auto& e:last.enemies)if(e.alive)minDistance=std::min(minDistance,dist(candidate,center(e.bounds)));
                score=std::min(minDistance,250.0)-0.1*dist(candidate,{640,360});
                for(const auto& p:last.projectiles)if(p.faction==ProjectileFaction::Enemy)score-=80/std::max(1.0,dist(candidate,center(p.bounds)));
            } else {
                const EnemySnapshot* target=nearest;
                if(!target)for(const auto& e:last.enemies)if(e.alive && !(preserveBoss && e.kind==EnemyKind::Boss)){target=&e;break;}
                if(target)score=-dist(candidate,center(target->bounds));
                else score=-dist(candidate,{640,360});
            }
            if(score>movementBest){movementBest=score;c.movement=dir;}
        }
        return c;
    }
    bool prepare(){
        for(int i=0;i<60*240 && last.bossEncounter.phase==BossEncounterPhase::Inactive && last.state!=GameState::Gameover;++i)tick(command());
        const bool ready=last.bossEncounter.phase==BossEncounterPhase::Marker;
        CHECK_TRUE("real Simulation reaches terminal Boss marker",ready);
        if(!ready)std::fprintf(stderr,"  Boss prep state=%d wave=%d hp=%d enemies=%zu\n",static_cast<int>(last.state),last.currentWave,last.player.health,last.enemies.size());
        return ready;
    }
    bool emerge(){
        for(int i=0;i<180 && last.bossEncounter.phase!=BossEncounterPhase::Active && last.state==GameState::Playing;++i)tick({});
        const bool ready=last.bossEncounter.phase==BossEncounterPhase::Active;
        CHECK_TRUE("real Simulation reaches active Boss",ready);return ready;
    }
    void audit(){const auto& b=last.bossEncounter;
        CHECK_TRUE("bounded real Boss bullet pool",b.projectiles.size()+static_cast<std::size_t>(b.reservedBullets)<=48);
        CHECK_EQ("real member conservation",b.allocated,b.pending+b.spawned+b.cancelledRage+b.cancelledDeath+b.cancelledAbandon+b.forfeited);
        for(const auto& e:last.enemies)if(e.kind==EnemyKind::Boss){
            CHECK_TRUE("Boss body in world",e.bounds.x>=config.worldBounds.x && e.bounds.y>=config.worldBounds.y &&
                e.bounds.x+e.bounds.w<=config.worldBounds.x+config.worldBounds.w && e.bounds.y+e.bounds.h<=config.worldBounds.y+config.worldBounds.h);
            for(const auto& o:last.obstacles)CHECK_FALSE("Boss never inside obstacle",intersects(e.bounds,o.bounds));}
    }
};
GameplayConfig trial(){auto c=makeProductionGameplayConfig(GameplayRuleset::Roguelite,RogueliteContentVersion::Extended);
    c.playerInitialHealth=1000000;c.enemyContactDamage=0;c.enemyProjectileDamage=0;c.waveIntermissionDuration=0;
    c.fireInterval=0.03f;c.magazineCapacity=2000;c.reloadDuration=0.1f;c.playerProjectileSpeed=1500;c.playerProjectileSpreadDegrees=0;return c;}
void checkSimulationEntryAndBoundary(){
    Driver d(trial());if(!d.prepare())return;
    CHECK_EQ("ordinary wave ten once",1,static_cast<int>(std::count_if(d.all.begin(),d.all.end(),[](const auto& e){return e.type==GameEventType::WaveCompleted && e.value==10;})));
    CHECK_EQ("encounter starts once",1,count(d.all,GameEventType::BossEncounterStarted));
    CHECK_TRUE("no premature Victory",d.last.state==GameState::Playing);
    CHECK_TRUE("no body during marker",d.last.enemies.empty());
    CHECK_EQ("focus cleared at entry",0,d.last.focusStacks);CHECK_EQ("arc cleared at entry",0,d.last.arcCharge);
    const int hp=d.last.player.health;if(!d.emerge())return;d.audit();
    CHECK_EQ("marker and Emerging harmless",hp,d.last.player.health);CHECK_EQ("Boss spawn exactly once",1,count(d.all,GameEventType::BossSpawned));
}
// Real Simulation placement fault, through public configuration and InputCommand only.
//
// Fixture: a 200 x 200 world, a legal 48 px player start at (76,76), and
// playerSpawnSafeMargin = 0 so ordinary waves 1..10 (32 px bodies, 40 px Lancers,
// Chaser reinforcements) can still be placed and cleared. The Boss marker uses the
// fixed 96 px player margin of the encounter, not the configured margin.
//
// Independent impossibility argument (Boss body B = BossTuning::body = 72 px):
// the player body is clamped into the world, so its left edge px lies in
// [0, 152]. The protected square is [px-96, px+144] (same on y). A B px Boss body
// inside [0, 200] avoids it only if it lies wholly left (needs px-96 >= B, i.e.
// px >= 168), wholly right (needs x >= px+144 >= 144, so x+B >= 216 > 200), or
// likewise above or below. None is possible, for every player position, so every
// candidate is rejected and the bounded relocations must end in EncounterFault.
struct FaultGeometry { double left=0, right=0, top=0, bottom=0; int legalIntegerCandidates=0; bool playerInside=false; };
FaultGeometry faultGeometry(const Rect& world, const Rect& player){
    FaultGeometry g;
    g.playerInside=player.x>=world.x && player.y>=world.y &&
        player.x+player.w<=world.x+world.w && player.y+player.h<=world.y+world.h;
    const Rect protectedArea{player.x-96,player.y-96,player.w+192,player.h+192};
    g.left=protectedArea.x-world.x; g.right=world.x+world.w-(protectedArea.x+protectedArea.w);
    g.top=protectedArea.y-world.y; g.bottom=world.y+world.h-(protectedArea.y+protectedArea.h);
    // Exhaustive integer enumeration as a second, independent check.
    const int body=static_cast<int>(BossTuning::body);
    for(int y=static_cast<int>(world.y);y+body<=static_cast<int>(world.y+world.h);++y)
        for(int x=static_cast<int>(world.x);x+body<=static_cast<int>(world.x+world.w);++x){
            const Rect c{static_cast<float>(x),static_cast<float>(y),BossTuning::body,BossTuning::body};
            const bool overlaps=c.x<protectedArea.x+protectedArea.w && protectedArea.x<c.x+c.w &&
                c.y<protectedArea.y+protectedArea.h && protectedArea.y<c.y+c.h;
            if(!overlaps)++g.legalIntegerCandidates;
        }
    return g;
}
std::string faultDiagnostics(const Driver& f){
    std::ostringstream out;const auto& b=f.last.bossEncounter;
    out<<" state="<<static_cast<int>(f.last.state)<<" wave="<<f.last.currentWave
       <<" phase="<<static_cast<int>(b.phase)<<" relocations="<<b.placementRelocations
       <<" enemies="<<f.last.enemies.size()<<" player=("<<f.last.player.bounds.x<<","<<f.last.player.bounds.y<<")"
       <<" started="<<count(f.all,GameEventType::BossEncounterStarted)
       <<" failed="<<count(f.all,GameEventType::BossPlacementFailed);
    return out.str();
}
void checkSimulationPlacementFault(){
    auto fault=trial();
    fault.worldBounds={0,0,200,200};
    fault.playerStartPosition={76,76};
    fault.playerSpawnSafeMargin=0.0f;
    CHECK_TRUE("fault fixture keeps production per-wave maximum",fault.maximumEnemiesPerWave==16);
    CHECK_TRUE("fault fixture is a Boss-enabled run",bossEncounterEnabled(fault));
    Driver f(fault);
    CHECK_TRUE("fault fixture player start legal",faultGeometry(fault.worldBounds,f.last.player.bounds).playerInside);

    // Progress through the real ordinary waves to the Boss marker.
    for(int i=0;i<60*300 && f.last.bossEncounter.phase==BossEncounterPhase::Inactive &&
        f.last.state!=GameState::Gameover && f.last.state!=GameState::Victory;++i)f.tick(f.command());
    const bool entered=f.last.bossEncounter.phase==BossEncounterPhase::Marker;
    CHECK_TRUE("fault fixture reaches the real Boss marker:"+faultDiagnostics(f),entered);
    if(!entered){std::fprintf(stderr,"  Boss fault prep%s\n",faultDiagnostics(f).c_str());return;}
    CHECK_EQ("fault precondition: encounter started once",1,count(f.all,GameEventType::BossEncounterStarted));
    CHECK_EQ("fault precondition: ordinary wave ten completed once",1,static_cast<int>(std::count_if(f.all.begin(),f.all.end(),
        [](const GameEvent& e){return e.type==GameEventType::WaveCompleted && e.value==10;})));
    CHECK_EQ("fault precondition: wave ten",10,f.last.currentWave);
    CHECK_TRUE("fault precondition: still Playing",f.last.state==GameState::Playing);

    // Run the bounded marker relocations; the impossibility holds at every step.
    bool geometryHeld=true;int maxRelocations=0;
    for(int i=0;i<60*10 && f.last.state==GameState::Playing;++i){
        const FaultGeometry g=faultGeometry(fault.worldBounds,f.last.player.bounds);
        geometryHeld=geometryHeld && g.playerInside && g.left<BossTuning::body && g.right<BossTuning::body &&
            g.top<BossTuning::body && g.bottom<BossTuning::body &&
            g.legalIntegerCandidates==0;
        f.tick(f.command());
        maxRelocations=std::max(maxRelocations,f.last.bossEncounter.placementRelocations);
    }
    CHECK_TRUE("no legal Boss-size body exists at any observed player position",geometryHeld);
    const bool faulted=f.last.state==GameState::EncounterFault;
    CHECK_TRUE("exhausted placement reaches EncounterFault:"+faultDiagnostics(f),faulted);
    if(!faulted){std::fprintf(stderr,"  Boss fault run%s\n",faultDiagnostics(f).c_str());return;}
    CHECK_TRUE("encounter phase Fault",f.last.bossEncounter.phase==BossEncounterPhase::Fault);
    CHECK_EQ("bounded relocations used",3,maxRelocations);
    CHECK_EQ("one placement failure event",1,count(f.all,GameEventType::BossPlacementFailed));
    CHECK_EQ("one EncounterFault state change",1,static_cast<int>(std::count_if(f.all.begin(),f.all.end(),[](const GameEvent& e){
        return e.type==GameEventType::GameStateChanged && e.value==static_cast<int>(GameState::EncounterFault);})));
    CHECK_EQ("no Boss ever spawned",0,count(f.all,GameEventType::BossSpawned));
    CHECK_FALSE("no Boss entity",std::any_of(f.last.enemies.begin(),f.last.enemies.end(),[](const EnemySnapshot& e){return e.kind==EnemyKind::Boss;}));
    CHECK_EQ("no completion",0,count(f.all,GameEventType::BossEncounterCompleted));

    // Frozen timers: movement and time do nothing in the fault state.
    const Rect frozenPlayer=f.last.player.bounds;const float frozenProgress=f.last.bossEncounter.progress;
    const int frozenRelocations=f.last.bossEncounter.placementRelocations;
    for(int i=0;i<60;++i){InputCommand move;move.movement={1,1};move.fireHeld=true;f.tick(move);}
    CHECK_TRUE("fault freezes the player",f.last.player.bounds.x==frozenPlayer.x && f.last.player.bounds.y==frozenPlayer.y);
    CHECK_NEAR("fault freezes encounter progress",frozenProgress,f.last.bossEncounter.progress);
    CHECK_EQ("fault freezes relocations",frozenRelocations,f.last.bossEncounter.placementRelocations);
    CHECK_TRUE("fault state persists",f.last.state==GameState::EncounterFault);

    // Pause is ignored.
    InputCommand pause;pause.pausePressed=true;f.tick(pause);
    CHECK_TRUE("fault ignores pause",f.last.state==GameState::EncounterFault);
    CHECK_EQ("pause in fault records no state change",0,count(f.events,GameEventType::GameStateChanged));

    // Whole-run same-seed restart.
    InputCommand restart;restart.restartPressed=true;f.tick(restart);
    CHECK_TRUE("fault restart resumes Playing",f.last.state==GameState::Playing);
    CHECK_EQ("fault restart resets whole run to wave one",1,f.last.currentWave);
    CHECK_TRUE("fault restart clears encounter",f.last.bossEncounter.phase==BossEncounterPhase::Inactive &&
        f.last.bossEncounter.placementRelocations==0 && f.last.bossEncounter.allocated==0);
    CHECK_EQ("fault restart clears score",0,f.last.score);
}
void checkSimulationPauseResetAndFault(){
    Driver d(trial());if(!d.prepare())return;
    InputCommand pause;pause.pausePressed=true;d.tick(pause);const float progress=d.last.bossEncounter.progress;
    for(int i=0;i<90;++i)d.tick({});CHECK_NEAR("pause freezes marker",progress,d.last.bossEncounter.progress);
    d.tick(pause);CHECK_TRUE("resume Playing",d.last.state==GameState::Playing);
    d.sim.resetWithSeed(d.config.randomSeed);d.last=d.sim.snapshot();CHECK_TRUE("reset clears encounter",d.last.bossEncounter.phase==BossEncounterPhase::Inactive);
    checkSimulationPlacementFault();
}
void checkSimulationCallsRageAndDeath(){
    Driver d(trial());if(!d.prepare() || !d.emerge())return;
    for(int i=0;i<4000 && count(d.all,GameEventType::BossMinionSpawned)<3;++i){d.tick(d.command(true));d.audit();}
    CHECK_TRUE("real normal batch spawned",count(d.all,GameEventType::BossMinionSpawned)>=3);
    bool rage=false;
    for(int i=0;i<4000 && !rage && d.last.bossEncounter.phase!=BossEncounterPhase::Defeated;++i){
        InputCommand c=d.command(true);for(const auto& e:d.last.enemies)if(e.kind==EnemyKind::Boss){
            const Vec2 a=center(e.bounds),p=center(d.last.player.bounds);c.aimPosition=a;
            if(dist(a,p)>120){c.fireHeld=false;c.movement={a.x-p.x,a.y-p.y};}
            else {c.fireHeld=true;c.movement={};}
        }
        d.tick(c);d.audit();rage=count(d.all,GameEventType::BossRageTriggered)>0;
    }
    CHECK_TRUE("real weapon crosses rage threshold",rage);if(!rage)return;
    CHECK_TRUE("rage takes effect immediately, no Roar/Rally",d.last.bossEncounter.enraged &&
        d.last.bossEncounter.phase==BossEncounterPhase::Active);
    {   // Pause freezes the enraged Boss, its pending rage markers and its action.
        InputCommand pause;pause.pausePressed=true;d.tick(pause);
        const auto frozen=d.last.bossEncounter;Rect body{};
        for(const auto& e:d.last.enemies)if(e.kind==EnemyKind::Boss)body=e.bounds;
        double markerTime=0;for(const auto& m:frozen.markers)markerTime+=m.elapsed;
        for(int i=0;i<60;++i)d.tick({});
        double markerAfter=0;for(const auto& m:d.last.bossEncounter.markers)markerAfter+=m.elapsed;
        Rect bodyAfter{};for(const auto& e:d.last.enemies)if(e.kind==EnemyKind::Boss)bodyAfter=e.bounds;
        CHECK_TRUE("pause keeps the enraged attack phase and progress",d.last.bossEncounter.attack==frozen.attack &&
            d.last.bossEncounter.progress==frozen.progress && d.last.bossEncounter.pending==frozen.pending);
        CHECK_TRUE("pause freezes rage marker warnings",markerAfter==markerTime);
        CHECK_TRUE("pause freezes the Boss body",bodyAfter.x==body.x && bodyAfter.y==body.y);
        d.tick(pause);CHECK_TRUE("resumed after rage pause",d.last.state==GameState::Playing);
    }
    const int allocated=d.last.bossEncounter.allocated;
    for(int i=0;i<500 && !d.last.bossEncounter.enraged;++i){d.tick(d.command(true));d.audit();}
    CHECK_TRUE("real rage reaches enraged loop",d.last.bossEncounter.enraged);
    CHECK_EQ("rage exactly one event",1,count(d.all,GameEventType::BossRageTriggered));
    CHECK_EQ("no further allocations",allocated,d.last.bossEncounter.allocated);
    for(int i=0;i<5000 && d.last.state==GameState::Playing;++i){d.tick(d.command());d.audit();}
    CHECK_TRUE("clear Boss plus minions reaches Victory",d.last.state==GameState::Victory);
    CHECK_EQ("completion event once",1,count(d.all,GameEventType::BossEncounterCompleted));
}
void checkSimulationInvulnerableVolleyConsumption(){
    auto c=trial();c.playerInvulnerabilityDuration=4.0f;Driver d(c);if(!d.prepare() || !d.emerge())return;
    bool rejected=false;std::vector<EntityId> volley;
    for(int i=0;i<4000 && !rejected;++i){
        InputCommand command=d.command(true);
        for(const auto& e:d.last.enemies)if(e.kind==EnemyKind::Boss){const auto a=center(e.bounds),p=center(d.last.player.bounds);command.movement={a.x-p.x,a.y-p.y};}
        const int hp=d.last.player.health;const bool invulnerable=d.last.player.invulnerable;d.tick(command);d.audit();
        for(const auto& e:d.events)if(e.type==GameEventType::EnemyShot && e.sourceId==d.last.bossEncounter.bossId)volley.push_back(e.targetId);
        for(const auto& e:d.events)if(e.type==GameEventType::ProjectileHit && invulnerable &&
            std::find(volley.begin(),volley.end(),e.sourceId)!=volley.end()){
            CHECK_FALSE("rejected Boss bullet no damage event",std::any_of(d.events.begin(),d.events.end(),[&](const auto& x){return x.type==GameEventType::DamageApplied && x.sourceId==e.sourceId;}));
            CHECK_FALSE("rejected Boss bullet gone from snapshot",std::any_of(d.last.bossEncounter.projectiles.begin(),d.last.bossEncounter.projectiles.end(),[&](const auto& x){return x.id==e.sourceId;}));
            CHECK_EQ("rejected volley health unchanged",hp,d.last.player.health);rejected=true;
        }
    }
    CHECK_TRUE("real invulnerability rejects and consumes a Boss bullet",rejected);
}
void checkSimulationShortRunIsolation(){
    for(const auto ruleset:{GameplayRuleset::Legacy,GameplayRuleset::Roguelite}){
        auto c=trial();c.ruleset=ruleset;c.maximumWaves=2;Driver d(c);
        for(int i=0;i<12000 && d.last.state!=GameState::Victory && d.last.state!=GameState::Gameover;++i){
            InputCommand command=d.command();if(ruleset==GameplayRuleset::Legacy && d.last.state==GameState::UpgradeSelection)command.upgradeSelection=0;
            d.tick(command);CHECK_TRUE("short/Legacy run never starts Boss",d.last.bossEncounter.phase==BossEncounterPhase::Inactive);}
        CHECK_TRUE("short isolated run reaches Victory",d.last.state==GameState::Victory);
    }
}
void checkSimulationGameoverPrecedenceAndRestart(){
    auto c=trial();c.playerInitialHealth=15;Driver d(c);if(!d.prepare() || !d.emerge())return;
    for(int i=0;i<4000 && d.last.state==GameState::Playing;++i){InputCommand command=d.command(true);
        for(const auto& e:d.last.enemies)if(e.kind==EnemyKind::Boss){const Vec2 a=center(e.bounds),p=center(d.last.player.bounds);command.movement={a.x-p.x,a.y-p.y};}
        d.tick(command);d.audit();}
    CHECK_TRUE("real Boss attack ends run in Gameover",d.last.state==GameState::Gameover);if(d.last.state!=GameState::Gameover)return;
    CHECK_TRUE("Gameover abandons encounter",d.last.bossEncounter.phase==BossEncounterPhase::Abandoned);
    CHECK_EQ("Gameover frees volley reservation",0,d.last.bossEncounter.reservedBullets);
    CHECK_TRUE("Gameover drops pending Boss projectiles",d.last.bossEncounter.projectiles.empty());
    CHECK_EQ("Gameover never completes encounter",0,count(d.all,GameEventType::BossEncounterCompleted));
    const int allocations=d.last.bossEncounter.allocated;for(int i=0;i<30;++i)d.tick({});
    CHECK_EQ("no allocations after Gameover",allocations,d.last.bossEncounter.allocated);
    InputCommand restart;restart.restartPressed=true;d.tick(restart);
    CHECK_TRUE("terminal restart returns to wave one",d.last.state==GameState::Playing && d.last.currentWave==1);
    CHECK_TRUE("terminal restart clears Boss and counters",d.last.bossEncounter.phase==BossEncounterPhase::Inactive && d.last.bossEncounter.allocated==0);
}
void checkSimulationExactBulletAttribution(){
    Driver d(trial());if(!d.prepare() || !d.emerge())return;
    bool windup=false;
    for(int i=0;i<5000 && !windup;++i){
        InputCommand c=d.command(true);
        for(const auto& e:d.last.enemies)if(e.kind==EnemyKind::Boss){const Vec2 a=center(e.bounds),p=center(d.last.player.bounds);c.movement={a.x-p.x,a.y-p.y};}
        d.tick(c);d.audit();
        windup=d.last.bossEncounter.phase==BossEncounterPhase::Active && d.last.bossEncounter.attack==BossAttackPhase::NovaWindup;
    }
    CHECK_TRUE("Nova windup prepared for attributed bullet hit",windup);if(!windup)return;
    const Vec2 origin=d.last.bossEncounter.origin,pc=center(d.last.player.bounds);
    std::vector<InputCommand> chosen;
    // The 1200 px ring reaches a player in the open long before the 200 px/s
    // bullets; its single hit grants 0.5 s of invulnerability, after which a
    // bullet on the same lane still applies. Stand on a genuine lane, record the
    // ring hit separately, and require a verified bullet hit.
    for(int lane=0;lane<12 && chosen.empty();++lane){
        const double angle=(d.last.bossEncounter.novaIndex%2?3.141592653589793/12:0)+lane*3.141592653589793/6;
        const Vec2 goal{origin.x+275*static_cast<float>(std::cos(angle)),origin.y+275*static_cast<float>(std::sin(angle))};
        if(goal.x<24 || goal.y<24 || goal.x>1256 || goal.y>696)continue;
        bool clear=true;for(const auto& o:d.last.obstacles){const Vec2 c=center(o.bounds);
            if(segmentOpenBoxContact(pc,goal,c,o.bounds.w/2+18,o.bounds.h/2+18)>=0)clear=false;}
        if(!clear)continue;
        Simulation copy=d.sim;std::vector<InputCommand> commands;bool bulletHit=false;
        for(int i=0;i<240 && !bulletHit;++i){
            const auto s=copy.snapshot();const Vec2 p=center(s.player.bounds);InputCommand c;c.aimPosition=p;
            if(dist(p,goal)>2)c.movement={goal.x-p.x,goal.y-p.y};commands.push_back(c);copy.step(c,step);
            for(const auto& event:copy.consumeEvents())if(event.type==GameEventType::DamageApplied && event.targetKind==GameEntityKind::Player &&
                event.sourceKind==GameEntityKind::Projectile && event.value==12)bulletHit=true;
            copy.consumePresentationEvents();copy.consumeRecordedInputs();
        }
        if(bulletHit)chosen=std::move(commands);
    }
    CHECK_FALSE("found a genuine Boss bullet route",chosen.empty());if(chosen.empty())return;
    const int initialHealth=d.last.player.health;bool hit=false;int applied=0;std::vector<EntityId> shotIds;
    for(const auto& c:chosen){d.tick(c);d.audit();
        for(const auto& e:d.events)if(e.type==GameEventType::EnemyShot && e.sourceId==d.last.bossEncounter.bossId){
            CHECK_TRUE("Boss shot names bullet",e.targetKind==GameEntityKind::Projectile && e.targetId!=invalidEntityId);shotIds.push_back(e.targetId);}
        for(const auto& e:d.events)if(e.type==GameEventType::DamageApplied && e.targetKind==GameEntityKind::Player){
            applied+=e.value;
            if(e.sourceKind==GameEntityKind::Enemy){
                CHECK_EQ("ring damage attributed to the Boss",static_cast<int>(d.last.bossEncounter.bossId),static_cast<int>(e.sourceId));
                CHECK_EQ("ring damage value",BossTuning::ringDamage,e.value);
            }
            if(e.sourceKind==GameEntityKind::Projectile && e.value==12){
                CHECK_EQ("Boss bullet target id",playerEntityId,e.targetId);
                CHECK_TRUE("damage source is a verified volley id",std::find(shotIds.begin(),shotIds.end(),e.sourceId)!=shotIds.end());
                CHECK_TRUE("matching projectile hit same step",std::any_of(d.events.begin(),d.events.end(),[&](const auto& h){return h.type==GameEventType::ProjectileHit && h.sourceId==e.sourceId && h.targetId==e.targetId;}));
                CHECK_TRUE("matching damage presentation",std::any_of(d.shown.begin(),d.shown.end(),[&](const auto& p){return p.type==PresentationEventType::PlayerDamaged && p.sourceId==e.sourceId && p.targetId==e.targetId && p.value==12;}));
                hit=true;}
        }
    }
    CHECK_EQ("full verified Boss volley",12,static_cast<int>(shotIds.size()));
    CHECK_TRUE("real Boss bullet applied exact damage",hit);
    CHECK_EQ("health delta equals the attributed damage",applied,initialHealth-d.last.player.health);
}
// ---------------------------------------------------------------------------
// Nova cover evidence (test-only, independent of production geometry helpers).
//
// segmentCrossesInterior: does the closed segment a->b pass through the OPEN
// interior of r with a positive length? Boundary-only contact (touching a face
// or a corner) is not a crossing; a start strictly inside is.
bool segmentCrossesInterior(Vec2 a,Vec2 b,const Rect& r){
    double t0=0.0,t1=1.0;
    const double start[2]={a.x,a.y},delta[2]={static_cast<double>(b.x)-a.x,static_cast<double>(b.y)-a.y};
    const double lo[2]={r.x,r.y},hi[2]={static_cast<double>(r.x)+r.w,static_cast<double>(r.y)+r.h};
    for(int axis=0;axis<2;++axis){
        if(std::fabs(delta[axis])<1e-12){
            if(!(start[axis]>lo[axis] && start[axis]<hi[axis]))return false;
            continue;
        }
        double u=(lo[axis]-start[axis])/delta[axis],v=(hi[axis]-start[axis])/delta[axis];
        if(u>v)std::swap(u,v);
        t0=std::max(t0,u);t1=std::min(t1,v);
    }
    return t0<t1;
}
// The ring band (inner, outer) against the player HITBOX distance interval from
// the release origin, and genuine cover by any obstacle interior.
struct RingExposure { bool bandOverlaps=false, covered=false; };
RingExposure ringExposure(Vec2 c,float inner,float outer,Rect box,const std::vector<ObstacleSnapshot>& obstacles){
    RingExposure r;
    const double dx=std::max({static_cast<double>(box.x)-c.x,0.0,c.x-static_cast<double>(box.x+box.w)});
    const double dy=std::max({static_cast<double>(box.y)-c.y,0.0,c.y-static_cast<double>(box.y+box.h)});
    const double nearDistance=std::hypot(dx,dy);
    const double farDistance=std::hypot(std::max(std::fabs(box.x-c.x),std::fabs(box.x+box.w-c.x)),
                                        std::max(std::fabs(box.y-c.y),std::fabs(box.y+box.h-c.y)));
    r.bandOverlaps=nearDistance<outer && farDistance>inner;
    for(const auto& o:obstacles)if(segmentCrossesInterior(c,center(box),o.bounds))r.covered=true;
    return r;
}
bool playerLegalAt(Vec2 c,const Rect& world,const std::vector<ObstacleSnapshot>& obstacles){
    const Rect b{c.x-24,c.y-24,48,48},m{c.x-18,c.y-18,36,36};
    if(!std::isfinite(c.x) || !std::isfinite(c.y))return false;
    if(b.x<world.x || b.y<world.y || b.x+b.w>world.x+world.w || b.y+b.h>world.y+world.h)return false;
    for(const auto& o:obstacles)if(intersects(m,o.bounds))return false;
    return true;
}
Rect hitboxOf(Rect bounds){return {bounds.x+bounds.w*0.2f,bounds.y+bounds.h*0.2f,bounds.w*0.6f,bounds.h*0.6f};}

// Player route planning over ALL obstacles: breadth-first search on an 8 px grid
// of legal player centres (the game's movement-hitbox rule, body inside the
// world), 8-connected without corner cutting. Returns waypoints and the length.
struct PlayerGrid {
    Rect world{};float cell=8;int columns=0,rows=0;std::vector<char> legal;
    PlayerGrid(const Rect& w,const std::vector<ObstacleSnapshot>& obstacles):world(w){
        columns=static_cast<int>(w.w/cell)+1;rows=static_cast<int>(w.h/cell)+1;
        legal.assign(static_cast<std::size_t>(columns*rows),0);
        for(int y=0;y<rows;++y)for(int x=0;x<columns;++x)
            legal[static_cast<std::size_t>(y*columns+x)]=playerLegalAt(at(x,y),w,obstacles)?1:0;
    }
    Vec2 at(int x,int y)const{return {world.x+x*cell,world.y+y*cell};}
    bool ok(int x,int y)const{return x>=0 && y>=0 && x<columns && y<rows && legal[static_cast<std::size_t>(y*columns+x)];}
    bool nearest(Vec2 p,int& ox,int& oy)const{
        const int cx=static_cast<int>(std::lround((p.x-world.x)/cell)),cy=static_cast<int>(std::lround((p.y-world.y)/cell));
        double best=std::numeric_limits<double>::infinity();
        for(int dy=-3;dy<=3;++dy)for(int dx=-3;dx<=3;++dx)if(ok(cx+dx,cy+dy)){
            const double d=dist(at(cx+dx,cy+dy),p);if(d<best){best=d;ox=cx+dx;oy=cy+dy;}}
        return best<std::numeric_limits<double>::infinity();
    }
    bool route(Vec2 from,Vec2 to,std::vector<Vec2>& waypoints,double& length)const{
        waypoints.clear();length=0;int sx=0,sy=0,gx=0,gy=0;
        if(!nearest(from,sx,sy) || !nearest(to,gx,gy))return false;
        std::vector<int> parent(static_cast<std::size_t>(columns*rows),-2);std::vector<int> queue;
        const int start=sy*columns+sx,goal=gy*columns+gx;parent[static_cast<std::size_t>(start)]=-1;queue.push_back(start);
        for(std::size_t head=0;head<queue.size();++head){
            const int current=queue[head];if(current==goal)break;
            const int x=current%columns,y=current/columns;
            for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){
                if(!dx && !dy)continue;
                if(!ok(x+dx,y+dy) || (dx && dy && (!ok(x+dx,y) || !ok(x,y+dy))))continue;
                const int next=(y+dy)*columns+x+dx;
                if(parent[static_cast<std::size_t>(next)]!=-2)continue;
                parent[static_cast<std::size_t>(next)]=current;queue.push_back(next);
            }
        }
        if(parent[static_cast<std::size_t>(goal)]==-2)return false;
        std::vector<Vec2> reversed;
        for(int node=goal;node!=-1;node=parent[static_cast<std::size_t>(node)])reversed.push_back(at(node%columns,node/columns));
        Vec2 previous=from;
        for(auto it=reversed.rbegin();it!=reversed.rend();++it){length+=dist(previous,*it);previous=*it;waypoints.push_back(*it);}
        // The caller supplies a target already legal against every obstacle.
        length+=dist(previous,to);waypoints.push_back(to);
        return true;
    }
};

// Evidence for ONE selected Nova, from its windup start until the same Nova
// has finished recovery (back to Stalk), with diagnostics.
struct NovaCoverEvidence {
    bool selected=false,vulnerableAtWindup=false,released=false,finished=false,brokenPhase=false;
    bool originStable=true,moved=false,positionsLegal=true;
    EntityId bossId=invalidEntityId;int novaIndex=-1,healthAtWindup=0,healthEnd=0;
    Vec2 windupOrigin{},releaseOrigin{},playerAtWindup{};
    int shots=0,coveredSweeps=0,exposedSweeps=0,damageEvents=0,damagePresentations=0;
    long windupStep=-1,releaseStep=-1,firstExposure=-1,firstCovered=-1,lastStep=-1;
    std::vector<EntityId> shotIds;std::string firstDamage;
    BossAttackPhase previousAttack=BossAttackPhase::Stalk;
    void select(const GameSnapshot& s,long stepIndex){
        selected=true;bossId=s.bossEncounter.bossId;novaIndex=s.bossEncounter.novaIndex;
        windupOrigin=s.bossEncounter.origin;playerAtWindup=center(s.player.bounds);
        vulnerableAtWindup=!s.player.invulnerable;healthAtWindup=s.player.health;healthEnd=s.player.health;
        windupStep=stepIndex;previousAttack=s.bossEncounter.attack;
    }
    void observe(const GameSnapshot& s,const std::vector<GameEvent>& events,const std::vector<PresentationEvent>& shown,
                 const Rect& world,long stepIndex){
        if(!selected || finished)return;
        lastStep=stepIndex;healthEnd=s.player.health;
        for(const auto& e:events){
            if(e.type==GameEventType::EnemyShot && e.sourceKind==GameEntityKind::Enemy && e.sourceId==bossId &&
               e.value==novaIndex && e.targetKind==GameEntityKind::Projectile){++shots;shotIds.push_back(e.targetId);}
            if(e.type==GameEventType::DamageApplied && e.targetKind==GameEntityKind::Player){
                ++damageEvents;
                if(firstDamage.empty()){
                    const bool volley=std::find(shotIds.begin(),shotIds.end(),e.sourceId)!=shotIds.end();
                    const char* kind=e.sourceKind==GameEntityKind::Enemy?(e.sourceId==bossId?"Boss ring/Ram":"other enemy")
                        :(volley?"this Nova's bullet":(e.sourceKind==GameEntityKind::Projectile?"other projectile":"other"));
                    firstDamage="tick="+std::to_string(e.tick)+" source="+std::to_string(static_cast<int>(e.sourceKind))+":"+
                        std::to_string(e.sourceId)+" target="+std::to_string(static_cast<int>(e.targetKind))+":"+
                        std::to_string(e.targetId)+" value="+std::to_string(e.value)+" ("+kind+")";
                }
            }
        }
        for(const auto& p:shown)damagePresentations+=p.type==PresentationEventType::PlayerDamaged ? 1 : 0;
        positionsLegal=positionsLegal && playerLegalAt(center(s.player.bounds),world,s.obstacles);
        const auto& b=s.bossEncounter;
        if(s.state!=GameState::Playing || b.phase!=BossEncounterPhase::Active){brokenPhase=true;finished=true;return;}
        if(b.attack==BossAttackPhase::Nova){
            if(!released){released=true;releaseOrigin=b.ringOrigin;releaseStep=stepIndex;
                originStable=originStable && b.ringOrigin.x==windupOrigin.x && b.ringOrigin.y==windupOrigin.y;}
            originStable=originStable && b.ringOrigin.x==releaseOrigin.x && b.ringOrigin.y==releaseOrigin.y;
            for(const auto& e:s.enemies)if(e.id==bossId && (center(e.bounds).x!=releaseOrigin.x || center(e.bounds).y!=releaseOrigin.y))moved=true;
        }
        // Release band, every expansion step and the final clamped step.
        if(b.attack==BossAttackPhase::Nova || (previousAttack==BossAttackPhase::Nova && b.attack==BossAttackPhase::Recover)){
            const auto x=ringExposure(b.ringOrigin,b.previousRingRadius-BossTuning::ringWidth,b.ringRadius,
                hitboxOf(s.player.bounds),s.obstacles);
            if(x.bandOverlaps){
                if(x.covered){++coveredSweeps;if(firstCovered<0)firstCovered=stepIndex;}
                else{++exposedSweeps;if(firstExposure<0)firstExposure=stepIndex;}
            }
        }
        if(released && previousAttack==BossAttackPhase::Recover && b.attack==BossAttackPhase::Stalk)finished=true;
        previousAttack=b.attack;
    }
    bool genuine()const{
        return selected && vulnerableAtWindup && released && finished && !brokenPhase && shots==12 &&
            coveredSweeps>0 && exposedSweeps==0 && damageEvents==0 && damagePresentations==0 &&
            healthEnd==healthAtWindup && originStable && moved && positionsLegal;
    }
    std::string text()const{
        char line[420];
        std::snprintf(line,sizeof(line),"windupStep=%ld origin=(%.1f,%.1f) release=(%.1f,%.1f)@%ld player=(%.1f,%.1f) dist=%.1f "
            "vulnerable=%d shots=%d covered=%d(first %ld) exposed=%d(first %ld) damage=%d moved=%d stable=%d finished=%d broken=%d",
            windupStep,windupOrigin.x,windupOrigin.y,releaseOrigin.x,releaseOrigin.y,releaseStep,playerAtWindup.x,playerAtWindup.y,
            dist(playerAtWindup,windupOrigin),vulnerableAtWindup,shots,coveredSweeps,firstCovered,exposedSweeps,firstExposure,
            damageEvents,moved,originStable,finished,brokenPhase);
        return std::string(line)+(firstDamage.empty()?"":" firstDamage["+firstDamage+"]");
    }
};
// The point behind obstacle r from the Boss: 26 px off the far face (2 px clear
// of the movement hitbox), aligned with the Boss along the face where possible.
bool coverTarget(const Rect& r,Vec2 boss,const Rect& world,const std::vector<ObstacleSnapshot>& obstacles,Vec2& out){
    for(float offset:{26.0f,34.0f,44.0f}){
        Vec2 t;
        if(r.w>=r.h)t={std::clamp(boss.x,r.x+30,r.x+r.w-30),boss.y<r.y+r.h/2?r.y+r.h+offset:r.y-offset};
        else t={boss.x<r.x+r.w/2?r.x+r.w+offset:r.x-offset,std::clamp(boss.y,r.y+30,r.y+r.h-30)};
        if(playerLegalAt(t,world,obstacles) && segmentCrossesInterior(boss,t,r)){out=t;return true;}
    }
    return false;
}
// Genuine cover against the 1200 px ring for the SAME Nova: the player moves
// behind a real obstacle BEFORE the selected windup (routes planned over all
// obstacles), stays there, and the release band and every expansion step
// including the final clamp are evaluated independently.
void checkSimulationCombinedNovaDodge(){
    // Oracle sanity: boundary-only contact is not cover; interior crossing is.
    const Rect box{10,10,10,10};
    CHECK_FALSE("oracle: grazing a face is not a crossing",segmentCrossesInterior({0,10},{30,10},box));
    CHECK_FALSE("oracle: touching a corner is not a crossing",segmentCrossesInterior({0,0},{10,10},box));
    CHECK_FALSE("oracle: ending on a face is not a crossing",segmentCrossesInterior({0,15},{10,15},box));
    CHECK_TRUE("oracle: passing through the interior is a crossing",segmentCrossesInterior({0,15},{30,15},box));
    CHECK_TRUE("oracle: starting inside is a crossing",segmentCrossesInterior({15,15},{40,40},box));

    struct Candidate{bool preset;MapId map;};
    const Candidate candidates[]={{false,MapId::Legacy},{true,MapId::Crossfire},{true,MapId::SplitCorridors},{true,MapId::BrokenDistrict}};
    std::string notes;
    for(const Candidate& candidate:candidates){
        Driver d(trial());
        if(candidate.preset && !d.setMap(candidate.map,d.config.randomSeed)){notes+=" [map rejected]";continue;}
        // Reach the active Boss through the real waves (quiet, bounded).
        for(int i=0;i<60*240 && d.last.bossEncounter.phase==BossEncounterPhase::Inactive && d.last.state!=GameState::Gameover;++i)d.tick(d.command());
        for(int i=0;i<240 && d.last.bossEncounter.phase!=BossEncounterPhase::Active && d.last.state==GameState::Playing;++i)d.tick({});
        if(d.last.bossEncounter.phase!=BossEncounterPhase::Active){
            notes+=" [map="+std::to_string(static_cast<int>(candidate.map))+" no active Boss state="+std::to_string(static_cast<int>(d.last.state))+"]";continue;}
        const Rect world=d.config.worldBounds;const auto obstacles=d.last.obstacles;const PlayerGrid grid(world,obstacles);
        std::vector<InputCommand> chosen;NovaCoverEvidence chosenEvidence;
        for(std::size_t index=0;index<obstacles.size() && chosen.empty();++index){
            const Rect r=obstacles[index].bounds;
            Simulation copy=d.sim;GameSnapshot s=copy.snapshot();std::vector<InputCommand> commands;
            NovaCoverEvidence evidence;std::vector<Vec2> waypoints;double routeLength=0;std::size_t waypoint=0;
            int replans=0,reachedWaypoints=0;bool settled=false,planned=false;Vec2 plannedTarget{};
            for(long stepIndex=0;stepIndex<60*45 && !evidence.finished;++stepIndex){
                Vec2 boss{};bool bossAlive=false;
                for(const auto& e:s.enemies)if(e.kind==EnemyKind::Boss && e.alive){boss=center(e.bounds);bossAlive=true;}
                if(!bossAlive || s.state!=GameState::Playing)break;
                const Vec2 p=center(s.player.bounds);InputCommand c;c.aimPosition=p;
                if(!evidence.selected){
                    // Pre-position: keep a live route to the cover point behind r.
                    Vec2 target{};
                    // Re-plan only when the cover point behind r moved by more than 24 px.
                    if(coverTarget(r,boss,world,obstacles,target) && (!planned || dist(target,plannedTarget)>24)){
                        if(grid.route(p,target,waypoints,routeLength)){waypoint=0;++replans;planned=true;plannedTarget=target;}
                    }
                    while(waypoint<waypoints.size() && dist(p,waypoints[waypoint])<=3){++waypoint;++reachedWaypoints;}
                    if(waypoint<waypoints.size())c.movement={waypoints[waypoint].x-p.x,waypoints[waypoint].y-p.y};
                    settled=waypoint>=waypoints.size() && !waypoints.empty();
                }
                commands.push_back(c);copy.step(c,step);
                const auto events=copy.consumeEvents();const auto shown=copy.consumePresentationEvents();copy.consumeRecordedInputs();
                const GameSnapshot after=copy.snapshot();
                if(!evidence.selected){
                    // Select the first Nova windup that starts with the player settled and vulnerable.
                    if(after.bossEncounter.phase==BossEncounterPhase::Active && after.bossEncounter.attack==BossAttackPhase::NovaWindup &&
                       s.bossEncounter.attack!=BossAttackPhase::NovaWindup && settled && !after.player.invulnerable)
                        evidence.select(after,stepIndex);
                } else evidence.observe(after,events,shown,world,stepIndex);
                s=after;
            }
            char head[200];std::snprintf(head,sizeof(head)," [map=%d obstacle=%zu(%.0f,%.0f,%.0f,%.0f) routeLength=%.0f waypoints=%d/%zu replans=%d ",
                static_cast<int>(candidate.map),index,r.x,r.y,r.w,r.h,routeLength,reachedWaypoints,waypoints.size(),replans);
            if(notes.size()<6000)notes+=head+(evidence.selected?evidence.text():std::string("no settled vulnerable Nova windup"))+"]";
            if(evidence.genuine()){chosen=std::move(commands);chosenEvidence=evidence;}
        }
        if(chosen.empty())continue;
        // Replay the selected commands on the asserted run with the same evidence.
        NovaCoverEvidence asserted;GameSnapshot previous=d.last;long stepIndex=0;
        for(const auto& c:chosen){
            d.tick(c);d.audit();
            if(!asserted.selected){
                if(d.last.bossEncounter.phase==BossEncounterPhase::Active && d.last.bossEncounter.attack==BossAttackPhase::NovaWindup &&
                   previous.bossEncounter.attack!=BossAttackPhase::NovaWindup && stepIndex==chosenEvidence.windupStep)
                    asserted.select(d.last,stepIndex);
            } else asserted.observe(d.last,d.events,d.shown,world,stepIndex);
            previous=d.last;++stepIndex;
        }
        const std::string detail=" ("+asserted.text()+")";
        CHECK_TRUE("the same Nova windup is selected on the asserted run"+detail,asserted.selected);
        CHECK_TRUE("player vulnerable when the selected windup begins"+detail,asserted.vulnerableAtWindup);
        CHECK_EQ("exactly twelve verified Boss volley shots of that Nova",12,asserted.shots);
        CHECK_TRUE("the band genuinely swept the covered player"+detail,asserted.coveredSweeps>0);
        CHECK_EQ("the band never swept the player uncovered",0,asserted.exposedSweeps);
        CHECK_EQ("no player DamageApplied"+detail,0,asserted.damageEvents);
        CHECK_EQ("no PlayerDamaged",0,asserted.damagePresentations);
        CHECK_EQ("no health loss",asserted.healthAtWindup,asserted.healthEnd);
        CHECK_TRUE("release origin equals windup origin and stays immutable",asserted.originStable);
        CHECK_TRUE("the Boss moved while the ring expanded",asserted.moved);
        CHECK_TRUE("player positions legal",asserted.positionsLegal);
        CHECK_TRUE("the same Nova finished recovery",asserted.finished && !asserted.brokenPhase);
        return;
    }
    CHECK_TRUE("a real full Nova has a sampled cover route:"+notes,false);
}
void checkSpriteFitAndRenderingState(){
    using namespace neon::sdl;
    CHECK_EQ("Boss alpha cutoff",17,static_cast<int>(AssetManager::visibleAlphaThreshold(TextureId::EnemyBoss)));
    CHECK_TRUE("Boss filtering linear",AssetManager::usesLinearFiltering(TextureId::EnemyBoss));
    const Rect fitted=bossSpriteDestination({100,100,BossTuning::body,BossTuning::body},1154,1009);
    CHECK_NEAR("Boss contain width",72,fitted.w);CHECK_NEAR("Boss contain height",72.0*1009/1154,fitted.h);
    CHECK_NEAR("Boss contain centred vertically",100+(72-72.0*1009/1154)/2,fitted.y);
    SDL_Surface* surface=SDL_CreateRGBSurfaceWithFormat(0,512,512,32,SDL_PIXELFORMAT_RGBA32);
    CHECK_TRUE("software surface created",surface!=nullptr);if(!surface)return;
    SDL_Renderer* renderer=SDL_CreateSoftwareRenderer(surface);CHECK_TRUE("software renderer created",renderer!=nullptr);
    if(!renderer){SDL_FreeSurface(surface);return;}
    SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_NONE);SDL_SetRenderDrawColor(renderer,11,22,33,44);
    GameSnapshot s;s.ruleset=GameplayRuleset::Roguelite;s.rogueliteContentVersion=RogueliteContentVersion::Extended;
    s.bossEncounter.phase=BossEncounterPhase::Active;s.bossEncounter.attack=BossAttackPhase::Nova;s.bossEncounter.origin={200,200};s.bossEncounter.ringRadius=100;
    EnemySnapshot e;e.kind=EnemyKind::Boss;e.bounds={100,100,BossTuning::body,BossTuning::body};BossVisualTracker tracker;
    drawBossTelegraphs(renderer,s);drawBossBody(renderer,nullptr,e,s.bossEncounter,tracker);drawBossProjectiles(renderer,s,tracker);
    Uint8 r,g,b,a;SDL_GetRenderDrawColor(renderer,&r,&g,&b,&a);SDL_BlendMode blend;SDL_GetRenderDrawBlendMode(renderer,&blend);
    CHECK_TRUE("Boss helpers restore renderer state",r==11 && g==22 && b==33 && a==44 && blend==SDL_BLENDMODE_NONE);
    SDL_DestroyRenderer(renderer);SDL_FreeSurface(surface);
}
void checkTrackerPauseAndReusedIdentity(){
    using namespace neon::sdl;BossVisualTracker t;GameSnapshot s;
    s.ruleset=GameplayRuleset::Roguelite;s.rogueliteContentVersion=RogueliteContentVersion::Extended;s.bossEncounter.bossId=2;
    EnemySnapshot e;e.id=2;e.kind=EnemyKind::Boss;e.alive=true;e.bounds={100,100,BossTuning::body,BossTuning::body};s.enemies.push_back(e);s.bossEncounter.attack=BossAttackPhase::Ram;t.update(s,step);
    s.enemies[0].bounds.x+=10;t.update(s,step);CHECK_EQ("one real dash afterimage",1,static_cast<int>(t.images.size()));
    const float age=t.images[0].age;s.state=GameState::Paused;t.update(s,1.0f);CHECK_NEAR("afterimage frozen in pause",age,t.images[0].age);
    t.clear();CHECK_TRUE("explicit same-identity reset clears trail",t.images.empty());
}
// Canonical production replay: bounded, test-only look-ahead pilot.
//
// Production gameplay values are untouched: every candidate run uses
// makeProductionGameplayConfig(Roguelite, Extended); only the seed and the preset
// map vary. The pilot acts through InputCommand only. When a threat is near, it
// scores a fixed set of movement choices by stepping ORDINARY COPIES of the real
// Simulation a short horizon ahead, and keeps the least damaging one. Copies never
// feed back into the real run except through the chosen command, so the recorded
// command list alone reproduces the real run. Static plausibility only: whether
// a candidate reaches the Boss is decided by the owner's run.
struct PilotStats {
    int decisions=0, rollouts=0, damageTaken=0, maxWave=0, steps=0;
    int lastDamageSourceKind=-1;
    EntityId lastDamageSourceId=invalidEntityId;
    RogueliteCoreType core=RogueliteCoreType::None;
};
constexpr int pilotInterval=8, pilotHorizon=20;
int pilotCard(const GameSnapshot& s,PilotStats& stats){
    if(s.panelKind==UpgradePanelKind::RogueliteCore){
        for(const RogueliteCoreType wanted:{RogueliteCoreType::ArcLink,RogueliteCoreType::FocusFire})
            for(int i=0;i<s.rogueliteOptionCount;++i)if(s.rogueliteOptions[static_cast<std::size_t>(i)].core==wanted){
                stats.core=wanted;return i;}
        return 0;
    }
    for(const RogueliteStrengtheningType wanted:{RogueliteStrengtheningType::ArmorCore,RogueliteStrengtheningType::MobilityCalibration,
        RogueliteStrengtheningType::FireRate,RogueliteStrengtheningType::DamageBoost})
        for(int i=0;i<s.rogueliteOptionCount;++i)
            if(s.rogueliteOptions[static_cast<std::size_t>(i)].strengthening==wanted)return i;
    return 0;
}
std::vector<Obstacle> obstaclesIn(const GameSnapshot& s){
    std::vector<Obstacle> out;for(const auto& o:s.obstacles)out.emplace_back(o.bounds);return out;
}
// Aim and fire at the nearest visible enemy with a first-order lead.
InputCommand pilotFire(const GameSnapshot& last,const GameSnapshot& previous){
    InputCommand c;const Vec2 pc=center(last.player.bounds);c.aimPosition={pc.x+1,pc.y};
    const auto obstacles=obstaclesIn(last);
    const EnemySnapshot* target=nullptr;double best=std::numeric_limits<double>::infinity();
    for(const auto& e:last.enemies)if(e.alive){
        const double d=dist(pc,center(e.bounds));
        if(d<best && hasLineOfSight(pc,center(e.bounds),obstacles)){best=d;target=&e;}
    }
    if(target){
        const Vec2 c0=center(target->bounds);Vec2 velocity{};
        for(const auto& e:previous.enemies)if(e.id==target->id){const Vec2 p=center(e.bounds);
            velocity={(c0.x-p.x)/step,(c0.y-p.y)/step};break;}
        const float speed=std::max(1.0f,last.rogueliteStats.projectileSpeed);
        const float t=static_cast<float>(best)/speed;
        c.aimPosition={c0.x+velocity.x*t,c0.y+velocity.y*t};c.fireHeld=true;
    }
    c.reloadPressed=last.player.ammoInMagazine==0 && !last.player.reloading;
    return c;
}
bool pilotThreatNear(const GameSnapshot& s){
    const Vec2 pc=center(s.player.bounds);
    for(const auto& e:s.enemies)if(e.alive && dist(pc,center(e.bounds))<340)return true;
    for(const auto& p:s.projectiles)if(p.faction==ProjectileFaction::Enemy && dist(pc,center(p.bounds))<320)return true;
    for(const auto& p:s.bossEncounter.projectiles)if(dist(pc,p.center)<360)return true;
    return s.bossEncounter.phase==BossEncounterPhase::Active &&
        (s.bossEncounter.attack==BossAttackPhase::NovaWindup || s.bossEncounter.attack==BossAttackPhase::Nova ||
         s.bossEncounter.attack==BossAttackPhase::RamWindup || s.bossEncounter.attack==BossAttackPhase::Ram);
}
// Score of holding `command` for the horizon on a copy: damage dominates,
// then death, then kills, closeness to enemies and walls.
double pilotRollout(const Simulation& sim,const InputCommand& command,const Rect& world){
    Simulation copy=sim;
    for(int i=0;i<pilotHorizon && copy.state()==GameState::Playing;++i)copy.step(command,step);
    double damage=0;int hits=0,kills=0;bool dead=false;
    for(const auto& e:copy.consumeEvents()){
        if(e.type==GameEventType::DamageApplied && e.targetKind==GameEntityKind::Player)damage+=e.value;
        if(e.type==GameEventType::ProjectileHit && e.targetKind==GameEntityKind::Player)++hits;
        if(e.type==GameEventType::EntityDied && e.sourceKind==GameEntityKind::Enemy)++kills;
        if(e.type==GameEventType::EntityDied && e.sourceKind==GameEntityKind::Player)dead=true;
    }
    copy.consumePresentationEvents();copy.consumeRecordedInputs();
    const GameSnapshot s=copy.snapshot();dead=dead || s.state==GameState::Gameover;
    const Vec2 pc=center(s.player.bounds);double nearest=400;
    for(const auto& e:s.enemies)if(e.alive)nearest=std::min(nearest,dist(pc,center(e.bounds)));
    const double wall=std::min({static_cast<double>(s.player.bounds.x-world.x),
        static_cast<double>(world.x+world.w-(s.player.bounds.x+s.player.bounds.w)),
        static_cast<double>(s.player.bounds.y-world.y),
        static_cast<double>(world.y+world.h-(s.player.bounds.y+s.player.bounds.h))});
    return (dead?-1e7:0.0)-1000.0*damage-300.0*hits+20.0*kills
        -3.0*std::max(0.0,170.0-nearest)-1.0*std::max(0.0,90.0-wall);
}
InputCommand pilotDecide(const Simulation& sim,const GameSnapshot& last,const GameSnapshot& previous,
                         Vec2 previousMovement,const Rect& world,PilotStats& stats){
    InputCommand base=pilotFire(last,previous);
    if(!pilotThreatNear(last)){
        // Calm: close in on the nearest enemy so waves keep progressing.
        const Vec2 pc=center(last.player.bounds);double best=std::numeric_limits<double>::infinity();
        for(const auto& e:last.enemies)if(e.alive){const double d=dist(pc,center(e.bounds));
            if(d<best){best=d;base.movement={center(e.bounds).x-pc.x,center(e.bounds).y-pc.y};}}
        return base;
    }
    ++stats.decisions;
    std::vector<Vec2> choices{previousMovement,{0,0}};
    for(int i=0;i<8;++i){const double a=i*3.141592653589793/4;
        choices.push_back({static_cast<float>(std::cos(a)),static_cast<float>(std::sin(a))});}
    double bestScore=-std::numeric_limits<double>::infinity();Vec2 bestMovement{};
    for(const Vec2 movement:choices){
        InputCommand candidate=base;candidate.movement=movement;
        const double score=pilotRollout(sim,candidate,world);++stats.rollouts;
        if(score>bestScore){bestScore=score;bestMovement=movement;}
    }
    base.movement=bestMovement;return base;
}
bool bossRealAttack(const Driver& d){
    const auto& b=d.last.bossEncounter;
    return (b.attack==BossAttackPhase::Ram && b.travelled>0) ||
        std::any_of(d.events.begin(),d.events.end(),[&](const GameEvent& e){return e.type==GameEventType::EnemyShot &&
            e.sourceKind==GameEntityKind::Enemy && e.sourceId==b.bossId && b.bossId!=invalidEntityId &&
            e.targetKind==GameEntityKind::Projectile;});
}
void checkCanonicalProductionReplay(){
    struct Candidate { MapId map; std::uint32_t seed; };
    const Candidate candidates[]={{MapId::Crossfire,1337u},{MapId::Crossfire,7u},{MapId::BrokenDistrict,424242u},
        {MapId::SplitCorridors,31337u},{MapId::Crossfire,20261010u}};
    bool found=false;std::string diagnostics;
    for(const Candidate& candidate:candidates){
        const std::uint32_t seed=candidate.seed;const MapId map=candidate.map;
        auto config=makeProductionGameplayConfig(GameplayRuleset::Roguelite,RogueliteContentVersion::Extended);
        config.randomSeed=seed;Driver original(config);bool realAttack=false;
        const bool validMap=original.setMap(map,seed);CHECK_TRUE("canonical preset map reset",validMap);if(!validMap)return;
        PilotStats stats;GameSnapshot previous=original.last;InputCommand current;int sinceDecision=pilotInterval;
        for(int i=0;i<60*60*15 && original.last.state!=GameState::Gameover && original.last.state!=GameState::Victory &&
            original.last.state!=GameState::EncounterFault;++i){
            InputCommand command;
            if(original.last.state==GameState::UpgradeSelection){
                command.upgradeSelection=pilotCard(original.last,stats);sinceDecision=pilotInterval;
            }
            else if(original.last.state==GameState::Playing){
                if(sinceDecision>=pilotInterval){
                    current=pilotDecide(original.sim,original.last,previous,current.movement,config.worldBounds,stats);sinceDecision=0;
                } else {
                    InputCommand refreshed=pilotFire(original.last,previous);refreshed.movement=current.movement;current=refreshed;
                }
                command=current;++sinceDecision;
            }
            previous=original.last;original.tick(command);
            original.sim.consumeRecordedInputs();   // frames are kept by the Driver; keeps copies small
            ++stats.steps;stats.maxWave=std::max(stats.maxWave,original.last.currentWave);
            for(const auto& e:original.events)if(e.type==GameEventType::DamageApplied && e.targetKind==GameEntityKind::Player){
                stats.damageTaken+=e.value;
                stats.lastDamageSourceKind=static_cast<int>(e.sourceKind);stats.lastDamageSourceId=e.sourceId;}
            realAttack=bossRealAttack(original);
            if(original.last.bossEncounter.phase==BossEncounterPhase::Active && realAttack)break;
        }
        char line[400];
        std::snprintf(line,sizeof(line)," [map=%d seed=%u state=%d wave=%d maxWave=%d hp=%d steps=%d bossPhase=%d attack=%d"
            " core=%d decisions=%d rollouts=%d damageTaken=%d lastDamageFrom=%d:%u]",
            static_cast<int>(map),seed,static_cast<int>(original.last.state),original.last.currentWave,stats.maxWave,
            original.last.player.health,stats.steps,static_cast<int>(original.last.bossEncounter.phase),
            static_cast<int>(realAttack),static_cast<int>(stats.core),stats.decisions,stats.rollouts,stats.damageTaken,
            stats.lastDamageSourceKind,static_cast<unsigned>(stats.lastDamageSourceId));
        diagnostics+=line;std::fprintf(stderr,"  Boss replay candidate%s\n",line);
        if(original.last.bossEncounter.phase!=BossEncounterPhase::Active || !realAttack)continue;
        ReplayTape tape;tape.randomSeed=seed;tape.mapId=map;tape.ruleset=config.ruleset;tape.contentVersion=config.rogueliteContentVersion;
        tape.fixedDt=step;tape.frames=original.frames;std::stringstream bytes;std::string error;
        const bool wrote=writeReplay(bytes,tape,error);CHECK_TRUE("production tape writes",wrote);if(!wrote)return;
        ReplayTape restored;const bool read=readReplay(bytes,restored,error);CHECK_TRUE("production tape restores",read);if(!read)return;
        CHECK_EQ("restored tape format 5",5u,restored.version);
        CHECK_TRUE("restored tape keeps the production profile identity",restored.ruleset==GameplayRuleset::Roguelite &&
            restored.contentVersion==RogueliteContentVersion::Extended && restored.mapId==map && restored.randomSeed==seed);
        auto rebuilt=makeProductionGameplayConfig(restored.ruleset,restored.contentVersion);rebuilt.randomSeed=restored.randomSeed;Driver replay(rebuilt),reference(config);
        const bool replayMap=replay.setMap(restored.mapId,restored.randomSeed),referenceMap=reference.setMap(map,seed);
        CHECK_TRUE("restored and reference preset maps valid",replayMap && referenceMap);if(!replayMap || !referenceMap)return;
        for(const auto& frame:restored.frames){replay.tick(frame.command);reference.tick(frame.command);
            const auto& a=reference.last;const auto& b=replay.last;
            CHECK_TRUE("canonical per-step state identical",a.state==b.state && a.mapId==b.mapId && a.currentWave==b.currentWave &&
                a.score==b.score && a.player.health==b.player.health && a.player.bounds.x==b.player.bounds.x && a.player.bounds.y==b.player.bounds.y &&
                a.focusStacks==b.focusStacks && a.arcCharge==b.arcCharge && a.enemies.size()==b.enemies.size() && a.projectiles.size()==b.projectiles.size() &&
                a.bossEncounter.phase==b.bossEncounter.phase && a.bossEncounter.attack==b.bossEncounter.attack && a.bossEncounter.health==b.bossEncounter.health &&
                a.bossEncounter.allocated==b.bossEncounter.allocated && a.bossEncounter.projectiles.size()==b.bossEncounter.projectiles.size());
            if(a.enemies.size()==b.enemies.size())for(std::size_t j=0;j<a.enemies.size();++j){const auto& x=a.enemies[j];const auto& y=b.enemies[j];
                CHECK_TRUE("canonical enemy state identical",x.id==y.id && x.kind==y.kind && x.health==y.health && x.bounds.x==y.bounds.x && x.bounds.y==y.bounds.y);}
            if(a.bossEncounter.projectiles.size()==b.bossEncounter.projectiles.size())for(std::size_t j=0;j<a.bossEncounter.projectiles.size();++j){
                const auto& x=a.bossEncounter.projectiles[j];const auto& y=b.bossEncounter.projectiles[j];
                CHECK_TRUE("canonical owned bullet state identical",x.id==y.id && x.owner==y.owner && x.novaIndex==y.novaIndex &&
                    x.reflections==y.reflections && x.age==y.age && x.center.x==y.center.x && x.center.y==y.center.y &&
                    x.direction.x==y.direction.x && x.direction.y==y.direction.y);}
        }
        CHECK_EQ("canonical full stream length",static_cast<int>(original.all.size()),static_cast<int>(replay.all.size()));
        if(original.all.size()!=replay.all.size())return;
        for(std::size_t i=0;i<original.all.size();++i){const auto& a=original.all[i];const auto& b=replay.all[i];
            CHECK_TRUE("canonical event identical",a.tick==b.tick && a.type==b.type && a.sourceKind==b.sourceKind && a.sourceId==b.sourceId &&
                a.targetKind==b.targetKind && a.targetId==b.targetId && a.value==b.value && a.position.x==b.position.x && a.position.y==b.position.y);}
        CHECK_EQ("canonical presentation stream length",static_cast<int>(original.allShown.size()),static_cast<int>(replay.allShown.size()));
        if(original.allShown.size()!=replay.allShown.size())return;
        for(std::size_t i=0;i<original.allShown.size();++i){const auto& a=original.allShown[i];const auto& b=replay.allShown[i];
            CHECK_TRUE("canonical presentation identical",a.tick==b.tick && a.type==b.type && a.sourceId==b.sourceId && a.targetId==b.targetId &&
                a.value==b.value && a.position.x==b.position.x && a.position.y==b.position.y && a.endPosition.x==b.endPosition.x &&
                a.endPosition.y==b.endPosition.y && a.hasEndPosition==b.hasEndPosition);}
        CHECK_EQ("canonical tick identical",original.sim.tick(),replay.sim.tick());
        CHECK_TRUE("replay reaches same real Boss attack",replay.last.bossEncounter.phase==BossEncounterPhase::Active &&
            replay.last.bossEncounter.attack==original.last.bossEncounter.attack && bossRealAttack(replay));
        found=true;break;
    }
    CHECK_TRUE("unchanged production profile must reach real Boss attack:"+diagnostics,found);
}
// Nova: 1200 px cap at 950 px/s, derived duration, immutable release origin
// while the Boss keeps moving, at 60 Hz and at larger steps.
void checkNovaTimelineAndReleaseOrigin(){
    CHECK_NEAR("ring cap 1200",1200,BossTuning::ringEnd);CHECK_NEAR("ring speed 950",950,BossTuning::ringSpeed);
    CHECK_NEAR("ring start 32",32,BossTuning::ringStart);CHECK_NEAR("band width 28",28,BossTuning::ringWidth);
    CHECK_EQ("ring damage 19",19,BossTuning::ringDamage);
    CHECK_TRUE("derived duration (1200-32)/950",std::fabs(BossTuning::ringDuration-1168.0/950.0)<1e-12);
    struct Expect{float dt;int steps;};
    for(const Expect expect:{Expect{step,74},Expect{0.1f,13},Expect{0.25f,5}}){
        const float dt=expect.dt;
        // Independent step count: the smallest n whose accumulated time reaches 1168/950 s.
        int independent=0;double accumulated=0;
        while(accumulated+1e-9<1168.0/950.0){accumulated+=static_cast<double>(dt);++independent;}
        CHECK_EQ("independent expansion step count",expect.steps,independent);
        ModuleRun m;if(!m.emerge())return;bool windup=false;
        for(int i=0;i<1600 && !windup;++i){m.nearBoss();m.tick(dt);windup=m.system.snapshot().attack==BossAttackPhase::NovaWindup;}
        CHECK_TRUE("Nova windup reached",windup);if(!windup)continue;
        const Vec2 preview=m.system.snapshot().origin;const Rect still=m.boss()->bounds();
        for(int i=0;i<200 && m.system.snapshot().attack==BossAttackPhase::NovaWindup;++i){
            m.tick(dt);CHECK_TRUE("Boss stands still through windup and release step",
                m.boss()->bounds().x==still.x && m.boss()->bounds().y==still.y);}
        auto s=m.system.snapshot();
        CHECK_TRUE("released",s.attack==BossAttackPhase::Nova);if(s.attack!=BossAttackPhase::Nova)continue;
        CHECK_TRUE("release origin equals windup preview",s.ringOrigin.x==preview.x && s.ringOrigin.y==preview.y);
        CHECK_TRUE("release origin is the actual Boss centre",s.ringOrigin.x==m.boss()->center().x && s.ringOrigin.y==m.boss()->center().y);
        CHECK_NEAR("release radius 32",32,s.ringRadius);
        const Vec2 origin=s.ringOrigin;double elapsed=0;int steps=0;bool moved=false;float lastRadius=32;
        while(steps<200){
            m.nearBoss();m.tick(dt);++steps;elapsed+=static_cast<double>(dt);s=m.system.snapshot();
            CHECK_TRUE("ring origin immutable",s.ringOrigin.x==origin.x && s.ringOrigin.y==origin.y);
            moved=moved || m.boss()->center().x!=origin.x || m.boss()->center().y!=origin.y;
            CHECK_NEAR("swept band starts at the previous radius",lastRadius,s.previousRingRadius);
            if(s.attack!=BossAttackPhase::Nova)break;
            CHECK_TRUE("time-based radius",std::fabs(std::min(1200.0,32.0+950.0*elapsed)-s.ringRadius)<0.01);
            CHECK_TRUE("radius below cap before the final step",s.ringRadius<1200);
            lastRadius=s.ringRadius;
        }
        CHECK_EQ("expansion steps",expect.steps,steps);
        CHECK_TRUE("final step clamps exactly to 1200",s.ringRadius==1200.0f);
        CHECK_TRUE("Nova ends in recovery",s.attack==BossAttackPhase::Recover);
        CHECK_TRUE("Boss moved during expansion",moved);
    }
}
// 72 px body: entity size, runtime hitbox, combined Ram half-extents and the
// Ram prediction derived from the actual body.
void checkBossBodyAndRamGeometry(){
    ModuleRun m;if(!m.emerge())return;
    const Rect b=m.boss()->bounds(),h=m.boss()->hitbox();
    CHECK_NEAR("Boss body 72",72,b.w);CHECK_NEAR("Boss body 72 high",72,b.h);
    CHECK_NEAR("Boss hitbox 43.2",43.2,h.w);CHECK_NEAR("Boss hitbox 43.2 high",43.2,h.h);
    const Rect ph{m.player.x+m.player.w*0.2f,m.player.y+m.player.h*0.2f,m.player.w*0.6f,m.player.h*0.6f};
    CHECK_NEAR("combined Ram half-extent 36",36,(h.w+ph.w)/2);
    bool ram=false;
    for(int i=0;i<1200 && !ram;++i){
        if(auto* boss=m.boss())m.player={boss->center().x+280-24,boss->center().y-24,48,48};
        m.tick();ram=m.system.snapshot().attack==BossAttackPhase::RamWindup;
    }
    CHECK_TRUE("Ram windup prepared",ram);if(!ram)return;
    const Rect body=m.boss()->bounds();const auto s=m.system.snapshot();
    CHECK_TRUE("Ram locked to +x",std::fabs(s.direction.x-1.0f)<1e-5f && std::fabs(s.direction.y)<1e-5f);
    const double room=static_cast<double>(m.world.x+m.world.w)-(static_cast<double>(body.x)+body.w);
    const double expected=room<=360.0?std::max(0.0,room-0.01):360.0;
    CHECK_TRUE("Ram prediction from the 72 px body",std::fabs(s.predictedDistance-expected)<1e-3);
}
// Narrow edge passages of the three preset maps, crossed by the real Boss body
// through the public Enemy movement the encounter uses (Enemy::update chase).
struct EdgePassage { const MapDefinition* map; Rect obstacle; int side; float gap; };
std::vector<EdgePassage> narrowEdgePassages(const Rect& world){
    std::vector<EdgePassage> out;
    for(const auto& map:presetMaps())for(const Rect& r:map.obstacleBounds){
        const float gaps[4]={r.y-world.y,world.y+world.h-(r.y+r.h),r.x-world.x,world.x+world.w-(r.x+r.w)};
        for(int side=0;side<4;++side)
            if(gaps[side]>BossTuning::body && gaps[side]<2*BossTuning::body)out.push_back({&map,r,side,gaps[side]});
    }
    return out;
}
bool bodyLegal(Vec2 c,const Rect& world,const std::vector<Obstacle>& obstacles){
    const float half=BossTuning::body/2;const Rect b{c.x-half,c.y-half,BossTuning::body,BossTuning::body};
    if(!std::isfinite(b.x) || !std::isfinite(b.y) || b.x<world.x || b.y<world.y ||
        b.x+b.w>world.x+world.w || b.y+b.h>world.y+world.h)return false;
    for(const auto& o:obstacles){const Rect r=o.bounds();
        if(b.x<r.x+r.w && r.x<b.x+b.w && b.y<r.y+r.h && r.y<b.y+b.h)return false;}
    return true;
}
void checkBossPassageTraversal(){
    const Rect world=GameplayConfig{}.worldBounds;const float half=BossTuning::body/2;
    const auto passages=narrowEdgePassages(world);
    int perMap[3]={0,0,0},fixtures=0,eighty=0;
    for(const auto& p:passages){
        std::vector<Obstacle> obstacles;for(Rect r:p.map->obstacleBounds)obstacles.emplace_back(r);
        const Rect o=p.obstacle;const bool horizontal=p.side<2;
        // Passage band (perpendicular) and its centre line; along-axis ends 60 px
        // beyond the obstacle, clamped so the body stays in the world.
        float band0=0,band1=0;
        if(p.side==0){band0=world.y;band1=o.y;}else if(p.side==1){band0=o.y+o.h;band1=world.y+world.h;}
        else if(p.side==2){band0=world.x;band1=o.x;}else{band0=o.x+o.w;band1=world.x+world.w;}
        const float mid=(band0+band1)/2;
        const float alongMin=horizontal?world.x+half:world.y+half,alongMax=horizontal?world.x+world.w-half:world.y+world.h-half;
        const float lo=std::clamp((horizontal?o.x:o.y)-60.0f,alongMin,alongMax);
        const float hi=std::clamp((horizontal?o.x+o.w:o.y+o.h)+60.0f,alongMin,alongMax);
        // Corner starts sit 45 px off the centre line towards the obstacle side,
        // beside the obstacle end, so the body must turn into the passage.
        const float open=(p.side==0 || p.side==2)?45.0f:-45.0f;
        const auto at=[&](float along,float across){return horizontal?Vec2{along,across}:Vec2{across,along};};
        struct Fixture{Vec2 start,target;const char* name;};
        const Fixture runs[4]={{at(lo,mid),at(hi,mid),"straight forward"},{at(hi,mid),at(lo,mid),"straight backward"},
            {at(lo,mid+open),at(hi,mid),"corner forward"},{at(hi,mid+open),at(lo,mid),"corner backward"}};
        const int mapIndex=p.map->id==MapId::Crossfire?0:(p.map->id==MapId::SplitCorridors?1:2);
        ++perMap[mapIndex];eighty+=p.gap<=80.0f;
        for(const Fixture& f:runs){
            ++fixtures;
            char label[200];std::snprintf(label,sizeof(label)," [%.*s obstacle(%.0f,%.0f,%.0f,%.0f) side=%d gap=%.0f %s]",
                static_cast<int>(p.map->key.size()),p.map->key.data(),o.x,o.y,o.w,o.h,p.side,p.gap,f.name);
            const bool legal=bodyLegal(f.start,world,obstacles) && bodyLegal(f.target,world,obstacles);
            CHECK_TRUE(std::string("passage endpoints legal")+label,legal);if(!legal)continue;
            Enemy boss{Vec2{f.start.x-half,f.start.y-half},BossTuning::body,BossTuning::stalkSpeed,840,EnemyKind::Boss,180,320,0.6f,1.2f,2};
            bool audit=true,through=false,reached=false;int steps=0;
            for(;steps<60*20 && !reached;++steps){
                boss.update(f.target,step,world,obstacles);
                const Vec2 c=boss.center();audit=audit && bodyLegal(c,world,obstacles);
                const float along=horizontal?c.x:c.y,across=horizontal?c.y:c.x;
                const float a0=horizontal?o.x:o.y,a1=horizontal?o.x+o.w:o.y+o.h;
                through=through || (along>a0 && along<a1 && across-half>=band0-1e-3f && across+half<=band1+1e-3f);
                reached=dist(c,f.target)<=3.0;
            }
            CHECK_TRUE(std::string("every step finite, in world, clear of obstacles")+label,audit);
            CHECK_TRUE(std::string("body travelled inside the passage")+label,through);
            CHECK_TRUE(std::string("bounded traversal reached the far side")+label,reached);
            if(!(audit && through && reached))std::fprintf(stderr,"  Boss passage%s steps=%d at (%.1f,%.1f)\n",
                label,steps,boss.center().x,boss.center().y);
        }
    }
    CHECK_TRUE("Crossfire narrow passages sampled",perMap[0]>0);
    CHECK_TRUE("SplitCorridors narrow passages sampled",perMap[1]>0);
    CHECK_TRUE("BrokenDistrict narrow passages sampled",perMap[2]>0);
    CHECK_EQ("80 px passages found (SplitCorridors 4, BrokenDistrict 1)",5,eighty);
    std::fprintf(stderr,"  Boss passages: %zu passages, %d fixtures\n",passages.size(),fixtures);
}
// One-time rage flash: exactly three 0.2 s red + 0.2 s normal cycles of Playing
// time, frozen by pause, single trigger, cleared by removal/reset, and the
// drawing restores texture and renderer state (texture and fallback).
GameSnapshot flashSnapshot(bool rage){
    GameSnapshot s;s.ruleset=GameplayRuleset::Roguelite;s.rogueliteContentVersion=RogueliteContentVersion::Extended;
    s.state=GameState::Playing;s.bossEncounter.phase=BossEncounterPhase::Active;s.bossEncounter.bossId=2;
    s.bossEncounter.rageTriggered=rage;
    EnemySnapshot e;e.id=2;e.kind=EnemyKind::Boss;e.alive=true;e.bounds={100,100,BossTuning::body,BossTuning::body};
    s.enemies.push_back(e);return s;
}
void checkRageFlashPresentation(){
    using namespace neon::sdl;
    BossVisualTracker t;t.update(flashSnapshot(false),step);
    CHECK_FALSE("no flash before rage",t.flashActive());
    t.update(flashSnapshot(true),0.05f);
    CHECK_TRUE("rage starts the flash",t.flashActive() && t.flashRed());CHECK_EQ("one trigger",1,t.flashTriggers());
    int redToNormal=0,normalToRed=0;bool wasRed=true;float played=0;bool pausedChecked=false;
    for(int i=0;i<100 && t.flashActive();++i){
        if(!pausedChecked && played>=0.3f){
            const float before=t.flashElapsed();auto paused=flashSnapshot(true);paused.state=GameState::Paused;
            t.update(paused,1.0f);CHECK_NEAR("pause freezes the flash",before,t.flashElapsed());
            CHECK_TRUE("flash still active after pause",t.flashActive());pausedChecked=true;
        }
        t.update(flashSnapshot(true),0.05f);played+=0.05f;
        if(!t.flashActive())break;
        const bool red=t.flashRed();
        redToNormal+=wasRed && !red;normalToRed+=!wasRed && red;wasRed=red;
    }
    CHECK_TRUE("pause was exercised",pausedChecked);
    CHECK_EQ("three red phases end",3,redToNormal);CHECK_EQ("red returns twice between cycles",2,normalToRed);
    CHECK_TRUE("total 1.2 s of Playing time",std::fabs(played-1.2f)<=0.051f);
    for(const auto phase:{BossEncounterPhase::Roar,BossEncounterPhase::Rally,BossEncounterPhase::Active}){
        auto s=flashSnapshot(true);s.bossEncounter.phase=phase;t.update(s,step);}
    CHECK_FALSE("Roar/Rally do not re-flash",t.flashActive());CHECK_EQ("still one trigger",1,t.flashTriggers());
    // Removal clears; a Boss first seen already enraged never flashes.
    auto removed=flashSnapshot(true);removed.enemies.clear();t.update(removed,step);
    t.update(flashSnapshot(true),step);CHECK_FALSE("no stale flash after removal",t.flashActive());
    // Reset mid-flash.
    BossVisualTracker r;r.update(flashSnapshot(false),step);r.update(flashSnapshot(true),step);
    CHECK_TRUE("second tracker flashing",r.flashActive());r.clear();
    CHECK_FALSE("reset clears the flash",r.flashActive());r.update(flashSnapshot(true),step);
    CHECK_FALSE("reused id already enraged after reset does not flash",r.flashActive());
    // Drawing during the red phase restores state; the fallback carries the red.
    SDL_Surface* surface=SDL_CreateRGBSurfaceWithFormat(0,256,256,32,SDL_PIXELFORMAT_RGBA32);
    CHECK_TRUE("flash surface",surface!=nullptr);if(!surface)return;
    SDL_Renderer* renderer=SDL_CreateSoftwareRenderer(surface);CHECK_TRUE("flash renderer",renderer!=nullptr);
    if(!renderer){SDL_FreeSurface(surface);return;}
    BossVisualTracker red;red.update(flashSnapshot(false),step);red.update(flashSnapshot(true),step);
    const auto snapshot=flashSnapshot(true);
    SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_NONE);SDL_SetRenderDrawColor(renderer,0,0,0,255);SDL_RenderClear(renderer);
    SDL_SetRenderDrawColor(renderer,11,22,33,44);
    drawBossBody(renderer,nullptr,snapshot.enemies[0],snapshot.bossEncounter,red);SDL_RenderFlush(renderer);
    Uint32 pixel=0;std::memcpy(&pixel,static_cast<const Uint8*>(surface->pixels)+136*surface->pitch+136*4,sizeof(pixel));
    Uint8 pr,pg,pb,pa;SDL_GetRGBA(pixel,surface->format,&pr,&pg,&pb,&pa);
    CHECK_TRUE("fallback body flashes red",pr==255 && pg<60 && pb<60);
    Uint8 r0,g0,b0,a0;SDL_GetRenderDrawColor(renderer,&r0,&g0,&b0,&a0);SDL_BlendMode blend;SDL_GetRenderDrawBlendMode(renderer,&blend);
    CHECK_TRUE("flash drawing restores renderer state",r0==11 && g0==22 && b0==33 && a0==44 && blend==SDL_BLENDMODE_NONE);
    SDL_Texture* texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,4,4);
    if(texture){SDL_SetTextureColorMod(texture,10,20,30);SDL_SetTextureAlphaMod(texture,40);
        drawBossBody(renderer,texture,snapshot.enemies[0],snapshot.bossEncounter,red);
        Uint8 tr,tg,tb,ta;SDL_GetTextureColorMod(texture,&tr,&tg,&tb);SDL_GetTextureAlphaMod(texture,&ta);
        CHECK_TRUE("flash restores texture modulation",tr==10 && tg==20 && tb==30 && ta==40);SDL_DestroyTexture(texture);}
    else CHECK_TRUE("flash texture created",false);
    SDL_DestroyRenderer(renderer);SDL_FreeSurface(surface);
}
// ---------------------------------------------------------------------------
// Rage pacing evidence. Durations are counted as consecutive snapshots of the
// same attack phase at 60 Hz (the transition step that enters a phase counts
// as its first snapshot). Independent expectations from the approved values:
// 1.2 s = 72, 1.3 s = 78, 0.8 s = 48, 1.0 s = 60, 0.9 s = 54, 0.75 s = 45,
// 0.30 s = 18; Nova expansion (1200 - 32) / 950 s = 74 snapshots.
struct AttackRuns {
    std::vector<std::pair<BossAttackPhase,int>> runs;
    void add(BossAttackPhase a){if(!runs.empty() && runs.back().first==a)++runs.back().second;else runs.push_back({a,1});}
    // Complete runs only: the first and the last run may be partial.
    template <typename F> void forInterior(F f)const{for(std::size_t i=1;i+1<runs.size();++i)f(i,runs[i].first,runs[i].second);}
};
void enrage(ModuleRun& m){
    Enemy* b=m.boss();if(!b)return;
    b->takeDamage(b->health()-300);m.system.checkRage(b);m.drain();
}
void ramTarget(ModuleRun& m){if(auto* b=m.boss())m.player={b->center().x+280-24,b->center().y-24,48,48};}

void checkRageThresholdFortyPercent(){
    CHECK_EQ("rage numerator",4,BossTuning::rageNumerator);CHECK_EQ("rage denominator",10,BossTuning::rageDenominator);
    CHECK_TRUE("default 336 of 840 enrages",bossRageThreshold(336,840));
    CHECK_FALSE("337 of 840 does not",bossRageThreshold(337,840));
    CHECK_TRUE("custom maximum 1000: 400",bossRageThreshold(400,1000));CHECK_FALSE("custom maximum 1000: 401",bossRageThreshold(401,1000));
    CHECK_TRUE("custom maximum 5: 2",bossRageThreshold(2,5));CHECK_FALSE("custom maximum 5: 3",bossRageThreshold(3,5));
    const int big=std::numeric_limits<int>::max();
    CHECK_TRUE("overflow-safe at INT_MAX (floor 40%)",bossRageThreshold(858993458,big));
    CHECK_FALSE("overflow-safe just above 40% of INT_MAX",bossRageThreshold(858993459,big));
    CHECK_FALSE("dead Boss never enrages",bossRageThreshold(0,840));CHECK_FALSE("invalid maximum",bossRageThreshold(10,0));
    CHECK_EQ("default health unchanged",840,bastionHealth(GameplayConfig{}));
    ModuleRun m;if(!m.emerge())return;
    m.boss()->takeDamage(840-337);m.system.checkRage(m.boss());m.drain();
    CHECK_EQ("337 does not trigger",0,count(m.events,GameEventType::BossRageTriggered));
    m.boss()->takeDamage(1);m.system.checkRage(m.boss());m.drain();
    CHECK_EQ("336 triggers once",1,count(m.events,GameEventType::BossRageTriggered));
    CHECK_TRUE("rage is immediate",m.system.snapshot().enraged && m.system.snapshot().phase==BossEncounterPhase::Active);
    m.boss()->takeDamage(100);m.system.checkRage(m.boss());m.drain();m.tick();m.system.checkRage(m.boss());m.drain();
    CHECK_EQ("still one trigger",1,count(m.events,GameEventType::BossRageTriggered));
    CHECK_EQ("one rage batch of nine",9,m.system.snapshot().allocated);
    ModuleRun same;if(!same.emerge())return;
    same.boss()->takeDamage(500);same.boss()->takeDamage(400);same.system.checkRage(same.boss());same.drain();
    CHECK_EQ("same-step lethal hits create no rage",0,count(same.events,GameEventType::BossRageTriggered));
    CHECK_EQ("no posthumous rage allocation",0,same.system.snapshot().allocated);
}
void checkNormalPacingUnchanged(){
    CHECK_TRUE("normal stalk 1.2",BossTuning::stalkNormal==1.2);CHECK_TRUE("normal Nova windup 1.2",BossTuning::novaWindupNormal==1.2);
    CHECK_TRUE("normal Ram windup 0.9",BossTuning::ramWindupNormal==0.9);CHECK_TRUE("normal Nova recovery 1.3",BossTuning::novaRecoveryNormal==1.3);
    CHECK_TRUE("normal Ram recoveries 1.4 / 2.4",BossTuning::ramRecoveryNormal==1.4 && BossTuning::ramObstructedRecoveryNormal==2.4);
    CHECK_TRUE("Call 0.8 / 0.8 / 9",BossTuning::callWindup==0.8 && BossTuning::callRecovery==0.8 && BossTuning::callCooldown==9.0);
    ModuleRun m;if(!m.emerge())return;AttackRuns runs;
    for(int i=0;i<1500;++i){m.nearBoss();m.tick();runs.add(m.system.snapshot().attack);m.audit();}
    int novaWindups=0,novas=0,stalks=0;
    runs.forInterior([&](std::size_t i,BossAttackPhase a,int n){
        const BossAttackPhase before=runs.runs[i-1].first;
        if(a==BossAttackPhase::NovaWindup){++novaWindups;CHECK_EQ("normal Nova windup 72 steps",72,n);}
        if(a==BossAttackPhase::Nova){++novas;CHECK_EQ("Nova expansion 74 steps",74,n);}
        if(a==BossAttackPhase::CallWindup)CHECK_EQ("normal Call windup 48 steps",48,n);
        if(a==BossAttackPhase::Recover && before==BossAttackPhase::Nova)CHECK_EQ("normal Nova recovery 78 steps",78,n);
        if(a==BossAttackPhase::Recover && before==BossAttackPhase::CallWindup)CHECK_EQ("normal Call recovery 48 steps",48,n);
        if(a==BossAttackPhase::Stalk){++stalks;CHECK_EQ("normal attack-free Stalk 72 steps",72,n);}
    });
    CHECK_TRUE("normal cycle observed",novaWindups>=2 && novas>=2 && stalks>=2);
}
void checkRagePacingTimings(){
    // Nova cycle in rage: windup 60, expansion 74, no recovery, no Stalk wait.
    {ModuleRun m;if(!m.emerge())return;enrage(m);AttackRuns runs;
        for(int i=0;i<1200;++i){m.nearBoss();m.tick();runs.add(m.system.snapshot().attack);m.audit();}
        int windups=0;
        runs.forInterior([&](std::size_t,BossAttackPhase a,int n){
            if(a==BossAttackPhase::NovaWindup){++windups;CHECK_EQ("rage Nova windup 60 steps",60,n);}
            if(a==BossAttackPhase::Nova)CHECK_EQ("rage Nova expansion 74 steps",74,n);
            if(a==BossAttackPhase::Stalk)CHECK_EQ("rage selects on the next step",1,n);
            CHECK_TRUE("no rage Nova recovery",a!=BossAttackPhase::Recover);
            CHECK_TRUE("no Call after rage",a!=BossAttackPhase::CallWindup);
        });
        CHECK_TRUE("rage Nova cycles observed",windups>=3);}
    // Ram in rage: windup 45; unobstructed end goes straight to Stalk; an
    // obstruction keeps exactly 0.30 s (18 steps) from the obstruction step.
    {ModuleRun m;if(!m.emerge())return;enrage(m);AttackRuns runs;std::vector<bool> obstructedAtEnd;
        BossAttackPhase previous=m.system.snapshot().attack;
        for(int i=0;i<1200;++i){ramTarget(m);m.tick();const auto s=m.system.snapshot();runs.add(s.attack);m.audit();
            if(previous==BossAttackPhase::Ram && s.attack!=BossAttackPhase::Ram)obstructedAtEnd.push_back(s.obstructed);previous=s.attack;}
        int rams=0;std::size_t end=0;
        runs.forInterior([&](std::size_t i,BossAttackPhase a,int n){
            if(a==BossAttackPhase::RamWindup){++rams;CHECK_EQ("rage Ram windup 45 steps",45,n);}
            if(a==BossAttackPhase::Ram && i+1<runs.runs.size() && end<obstructedAtEnd.size()){
                const bool obstructed=obstructedAtEnd[end++];const auto& next=runs.runs[i+1];
                if(obstructed)CHECK_TRUE("obstructed rage Ram recovers 18 steps",next.first==BossAttackPhase::Recover && next.second==18);
                else CHECK_TRUE("unobstructed rage Ram goes straight to Stalk",next.first==BossAttackPhase::Stalk);
            }
            if(a==BossAttackPhase::Stalk)CHECK_EQ("rage Stalk one step",1,n);
        });
        CHECK_TRUE("rage Rams observed",rams>=2);}
    // Explicit wall obstruction in rage.
    {ModuleRun m;if(!m.emerge())return;enrage(m);bool walled=false;AttackRuns runs;
        for(int i=0;i<900;++i){ramTarget(m);m.tick();const auto s=m.system.snapshot();
            if(!walled && s.attack==BossAttackPhase::RamWindup){const Rect b=m.boss()->bounds();
                m.obstacles={Obstacle{{b.x+b.w+100,0,10,m.world.h}}};walled=true;}
            if(walled)runs.add(s.attack);
            if(walled && runs.runs.size()>=4)break;}
        CHECK_TRUE("wall placed for a rage Ram",walled);
        CHECK_TRUE("rage Ram hit the wall and kept exactly 18 recovery steps",runs.runs.size()>=4 &&
            runs.runs[1].first==BossAttackPhase::Ram && runs.runs[2].first==BossAttackPhase::Recover && runs.runs[2].second==18 &&
            runs.runs[3].first==BossAttackPhase::Stalk);}
}
void checkRageCrossingInProgress(){
    // (a) A committed normal Nova windup keeps its full 72 steps.
    {ModuleRun m;if(!m.emerge())return;int n=0;
        for(int i=0;i<1600 && m.system.snapshot().attack!=BossAttackPhase::NovaWindup;++i){m.nearBoss();m.tick();}
        CHECK_TRUE("normal Nova windup reached",m.system.snapshot().attack==BossAttackPhase::NovaWindup);n=1;
        for(int i=0;i<10;++i){m.nearBoss();m.tick();++n;}enrage(m);
        while(n<200){m.nearBoss();m.tick();if(m.system.snapshot().attack!=BossAttackPhase::NovaWindup)break;++n;}
        CHECK_EQ("rage never shortens a committed windup",72,n);
        CHECK_TRUE("the same Nova is released, not an early attack",m.system.snapshot().attack==BossAttackPhase::Nova);}
    // (b) A running normal Ram finishes its motion; rage rules apply at its end.
    {ModuleRun m;if(!m.emerge())return;
        for(int i=0;i<1600 && m.system.snapshot().attack!=BossAttackPhase::Ram;++i){ramTarget(m);m.tick();}
        CHECK_TRUE("normal Ram running",m.system.snapshot().attack==BossAttackPhase::Ram);
        ramTarget(m);m.tick();enrage(m);int motion=0;
        while(motion<60 && m.system.snapshot().attack==BossAttackPhase::Ram){ramTarget(m);m.tick();++motion;}
        const auto s=m.system.snapshot();
        CHECK_TRUE("Ram motion completed under rage",s.travelled>0);
        if(s.obstructed)CHECK_TRUE("obstructed end uses the rage recovery",s.attack==BossAttackPhase::Recover);
        else CHECK_TRUE("unobstructed end goes straight to Stalk",s.attack==BossAttackPhase::Stalk);}
    // (c) Rage during ordinary Nova recovery removes the remaining wait.
    {ModuleRun m;if(!m.emerge())return;BossAttackPhase previous=BossAttackPhase::Stalk;bool inRecovery=false;
        for(int i=0;i<1600 && !inRecovery;++i){m.nearBoss();m.tick();const auto a=m.system.snapshot().attack;
            inRecovery=previous==BossAttackPhase::Nova && a==BossAttackPhase::Recover;previous=a;}
        CHECK_TRUE("normal Nova recovery reached",inRecovery);int n=1;
        for(int i=0;i<10;++i){m.nearBoss();m.tick();++n;
            CHECK_TRUE("ordinary Nova recovery still running before rage",m.system.snapshot().attack==BossAttackPhase::Recover);}
        CHECK_EQ("ordinary recovery ran 11 steps before the threshold",11,n);
        enrage(m);
        // Immediately after checkRage, without another actor step.
        CHECK_TRUE("remaining Nova recovery removed at the threshold",m.system.snapshot().attack==BossAttackPhase::Stalk);
        // A Nova is eligible (player within 220 px): the next actor step selects it.
        m.nearBoss();m.tick();
        CHECK_TRUE("next actor step selects the eligible action",m.system.snapshot().attack==BossAttackPhase::NovaWindup);}
    // (d) Rage during an obstructed normal recovery keeps 0.30 s in total from
    // the obstruction step, or adds nothing when that time has already passed.
    for(const int before:{5,30}){
        ModuleRun m;if(!m.emerge())return;bool walled=false;BossAttackPhase previous=BossAttackPhase::Stalk;bool recovering=false;
        for(int i=0;i<1600 && !recovering;++i){ramTarget(m);m.tick();const auto s=m.system.snapshot();
            if(!walled && s.attack==BossAttackPhase::RamWindup){const Rect b=m.boss()->bounds();
                m.obstacles={Obstacle{{b.x+b.w+100,0,10,m.world.h}}};walled=true;}
            recovering=walled && previous==BossAttackPhase::Ram && s.attack==BossAttackPhase::Recover && s.obstructed;previous=s.attack;}
        CHECK_TRUE("obstructed normal recovery reached",recovering);if(!recovering)continue;
        int n=1;for(int i=0;i<before;++i){m.tick();++n;}enrage(m);
        if(before<18){
            // Unexpired: still recovering right after checkRage; ends exactly at
            // obstruction + 0.30 s (18 snapshots counted from the obstruction step).
            CHECK_TRUE("unexpired obstructed recovery continues after the threshold",
                m.system.snapshot().attack==BossAttackPhase::Recover);
            while(n<200){m.tick();if(m.system.snapshot().attack!=BossAttackPhase::Recover)break;++n;}
            CHECK_EQ("obstructed recovery totals 0.30 s from the obstruction",18,n);
        } else {
            // Expired: Stalk immediately after checkRage, no extra transition step.
            CHECK_TRUE("expired obstructed recovery ends at the threshold",m.system.snapshot().attack==BossAttackPhase::Stalk);
            CHECK_EQ("elapsed obstruction time adds no further wait",before+1,n);
            // Arrange an eligible Nova (player within 220 px): the next actor step selects it.
            m.nearBoss();m.tick();
            CHECK_TRUE("next actor step selects the eligible action after expired recovery",
                m.system.snapshot().attack==BossAttackPhase::NovaWindup);
        }
    }
}
void checkRageMarkersWhileBossActs(){
    ModuleRun m;if(!m.emerge())return;
    ramTarget(m);const Rect fixedPlayer=m.player;enrage(m);m.audit();
    CHECK_EQ("nine rage members allocated once",9,m.system.snapshot().allocated);
    int firstAction=-1,firstSpawn=-1;
    for(int i=0;i<900;++i){m.player=fixedPlayer;m.tick();m.audit();const auto s=m.system.snapshot();
        if(firstAction<0 && s.attack!=BossAttackPhase::Stalk)firstAction=i;
        if(firstSpawn<0 && s.spawned>0)firstSpawn=i;
        CHECK_TRUE("no Roar/Rally stop",s.phase==BossEncounterPhase::Active);}
    const auto s=m.system.snapshot();
    CHECK_TRUE("the Boss acted while rage markers were still warning",firstAction>=0 && firstSpawn>=0 && firstAction<firstSpawn);
    CHECK_TRUE("full 1.2 s ground warning (not instant)",firstSpawn>=72);
    CHECK_EQ("all nine rage members spawned",9,s.spawned);CHECK_EQ("no rage member forfeited",0,s.forfeited);
    CHECK_EQ("no later summon allocation",9,s.allocated);
    int chasers=0,shooters=0;for(const auto& e:m.events)if(e.type==GameEventType::BossMinionSpawned){
        CHECK_TRUE("rage member key",e.value>=200 && e.value<209);if(e.value<206)++chasers;else ++shooters;}
    CHECK_EQ("six rage chasers",6,chasers);CHECK_EQ("three rage shooters",3,shooters);
}
void checkRageFasterVolleys(){
    ModuleRun m;if(!m.emerge())return;enrage(m);
    std::vector<int> releases;BossAttackPhase previous=m.system.snapshot().attack;std::size_t maxLoad=0;bool olderAlive=true;
    std::vector<EntityId> previousVolley;
    for(int i=0;i<1500;++i){m.nearBoss();m.tick();m.audit();const auto s=m.system.snapshot();
        maxLoad=std::max(maxLoad,s.projectiles.size()+static_cast<std::size_t>(s.reservedBullets));
        if(previous!=BossAttackPhase::Nova && s.attack==BossAttackPhase::Nova){
            releases.push_back(i);int newborn=0;bool anyOlder=previousVolley.empty();
            for(const auto& p:s.projectiles){newborn+=p.novaIndex==s.novaIndex-1 && p.age==0;
                anyOlder=anyOlder || std::find(previousVolley.begin(),previousVolley.end(),p.id)!=previousVolley.end();}
            CHECK_EQ("each rage release is a full volley",12,newborn);
            olderAlive=olderAlive && anyOlder;
            previousVolley.clear();for(const auto& p:s.projectiles)if(p.novaIndex==s.novaIndex-1)previousVolley.push_back(p.id);
        }
        previous=s.attack;}
    CHECK_TRUE("several rage volleys",releases.size()>=4);
    for(std::size_t i=1;i<releases.size();++i)CHECK_EQ("rage release-to-release 135 steps (60 + 74 + 1)",135,releases[i]-releases[i-1]);
    CHECK_TRUE("older volleys stay alive at the next release",olderAlive);
    CHECK_TRUE("live + reserved never above 48",maxLoad<=48);
    CHECK_EQ("no volley deferred at 60 Hz",0,m.system.snapshot().volleyDeferred);
}
void checkRageDeathAndReset(){
    ModuleRun m;if(!m.emerge())return;enrage(m);
    for(int i=0;i<10;++i){m.nearBoss();m.tick();}
    CHECK_EQ("rage members still warning",0,m.system.snapshot().spawned);
    m.boss()->takeDamage(100000);m.tick();m.audit();
    const auto s=m.system.snapshot();
    CHECK_TRUE("Boss death settles the encounter",s.phase==BossEncounterPhase::Defeated);
    CHECK_EQ("pending rage members cancelled by death",9,s.cancelledDeath);
    for(int i=0;i<200;++i){m.tick();m.audit();}
    CHECK_EQ("no rage member spawns after death",0,m.system.snapshot().spawned);
    CHECK_EQ("no rage re-trigger after death",1,count(m.events,GameEventType::BossRageTriggered));
    m.system.reset();CHECK_FALSE("reset clears rage",m.system.snapshot().rageTriggered || m.system.snapshot().enraged || m.system.started());
}
void runAll(){
    NEON_TEST_CASE(checkTuningAndIsolation);NEON_TEST_CASE(checkRicochetFreeAndFinalLife);
    NEON_TEST_CASE(checkRicochetThreeThenFourth);NEON_TEST_CASE(checkCornerAndDuplicateNormals);
    NEON_TEST_CASE(checkNoTunnellingAndInvalidStart);NEON_TEST_CASE(checkOpenBoundariesAndZeroLength);
    NEON_TEST_CASE(checkRingOpenBandAndCover);NEON_TEST_CASE(checkPlacementAndEmerging);
    NEON_TEST_CASE(checkMarkerRevalidationAndFault);NEON_TEST_CASE(checkFullVolleyAndTimeSteps);
    NEON_TEST_CASE(checkPlacementAllPresetSamples);
    NEON_TEST_CASE(checkCallsAndRageConservation);NEON_TEST_CASE(checkPendingCallCancellationAndLethalRage);
    NEON_TEST_CASE(checkAbandonDeathAndCompletion);NEON_TEST_CASE(checkPlacementForfeitsVisible);
    NEON_TEST_CASE(checkBoundedStress);NEON_TEST_CASE(checkSimulationEntryAndBoundary);
    NEON_TEST_CASE(checkOldVolleySurvivesNextRelease);NEON_TEST_CASE(checkRamSingleAttemptAndRecovery);
    NEON_TEST_CASE(checkOrdinaryOrphanBullets);NEON_TEST_CASE(checkSimulationInvulnerableVolleyConsumption);
    NEON_TEST_CASE(checkSimulationShortRunIsolation);
    NEON_TEST_CASE(checkSimulationGameoverPrecedenceAndRestart);
    NEON_TEST_CASE(checkSimulationPauseResetAndFault);NEON_TEST_CASE(checkSimulationCallsRageAndDeath);
    NEON_TEST_CASE(checkSimulationExactBulletAttribution);NEON_TEST_CASE(checkSpriteFitAndRenderingState);
    NEON_TEST_CASE(checkTrackerPauseAndReusedIdentity);NEON_TEST_CASE(checkCanonicalProductionReplay);
    NEON_TEST_CASE(checkSimulationCombinedNovaDodge);
    NEON_TEST_CASE(checkNovaTimelineAndReleaseOrigin);NEON_TEST_CASE(checkBossBodyAndRamGeometry);
    NEON_TEST_CASE(checkBossPassageTraversal);NEON_TEST_CASE(checkRageFlashPresentation);
    NEON_TEST_CASE(checkRageThresholdFortyPercent);NEON_TEST_CASE(checkNormalPacingUnchanged);
    NEON_TEST_CASE(checkRagePacingTimings);NEON_TEST_CASE(checkRageCrossingInProgress);
    NEON_TEST_CASE(checkRageMarkersWhileBossActs);NEON_TEST_CASE(checkRageFasterVolleys);
    NEON_TEST_CASE(checkRageDeathAndReset);
}
}
NEON_TEST_MAIN()
