// GeneralsX: opt-in, headless-only synthetic QA scenario; never part of ordinary play.
#include "PreRTS.h"
#include "MaverickAI.h"
#include "GameLogic/Damage.h"
#include <algorithm>
#include <cstdlib>

using namespace MaverickAI;

namespace
{
struct FocusedState
{
	UnsignedInt start = 0;
	Int trial = -1;
	ObjectID tunnel = INVALID_ID, lead = INVALID_ID, jets[2] = {INVALID_ID, INVALID_ID}, bus = INVALID_ID;
	std::vector<ObjectID> objects;
	std::vector<ObjectID> baseline;
	Coord3D center{}, home{};
};

Object *get(ObjectID id)
{
	return TheGameLogic->findObjectByID(id);
}

Coord3D ground(Coord3D p)
{
	p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
	return p;
}

Object *spawn(FocusedState &s, Player *p, const char *name, Coord3D pos, Real heading = 0)
{
	const ThingTemplate *type = TheThingFactory->findTemplate(name);
	if (!type)
	{
		printf("GX_QA_ERROR %u missing-template %s\n", TheGameLogic->getFrame(), name);
		return nullptr;
	}
	Object *o = TheThingFactory->newObject(type, p->getDefaultTeam());
	o->setPosition(&pos);
	o->setOrientation(heading);
	s.objects.push_back(o->getID());
	return o;
}

void clear(FocusedState &s)
{
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (std::find(s.baseline.begin(),s.baseline.end(),o->getID()) == s.baseline.end())
			if (!o->isEffectivelyDead())
			{
				if (Object *container = o->getContainedBy())
					if (container->getContain()) container->getContain()->removeFromContain(o, TRUE);
				TheGameLogic->destroyObject(o);
			}
	s.objects.clear();
}
}

Bool AIPlayer::runFocusedScenario()
{
	static const char *mode = std::getenv("GENERALSX_QA_SCENARIO");
	if (!mode || !TheGlobalData->m_headless || !TheGlobalData->m_aiTraceDamage ||
	    !TheGameLogic->isInReplayGame() || !TheGameLogic->followsAIRules(AI_RULES_FAST_RAID_CREWS))
		return FALSE;
	const Bool preferredStage = strcmp(mode, "buster-preferred-stage") == 0;
	const Bool adaptive = strcmp(mode, "buster-adaptive") == 0;
	const Bool confirm = strcmp(mode, "buster-confirm") == 0 || adaptive || preferredStage;
	const Bool split = strcmp(mode, "buster-split") == 0;
	const Bool buster = strcmp(mode, "buster") == 0 || split || confirm;
	const Bool bus = strcmp(mode, "bus") == 0;
	const Bool salvage = strcmp(mode, "demo-salvage") == 0;
	const Bool demo = strcmp(mode, "demo") == 0 || salvage;
	const Bool oil = strcmp(mode, "oil") == 0;
	const Bool hijackDetector = strcmp(mode, "hijack-detector") == 0;
	const Bool hijack = strcmp(mode, "hijack") == 0 || hijackDetector;
	if (!buster && !bus && !demo && !oil && !hijack) return FALSE;
	if (!m_player->getSide().startsWith(buster ? "America" : oil ? "China" : "GLA")) return TRUE;
	Player *enemy = nullptr;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p && p->isPlayableSide() && (hijack ? (p->getSide().startsWith("China") || p->getSide().startsWith("America")) : demo ? p->getSide().startsWith("China") : p->getSide().startsWith(buster || oil ? "GLA" : "America")) &&
		    m_player->getRelationship(p->getDefaultTeam()) == ENEMIES) { enemy = p; break; }
	}
	if (!enemy) return TRUE;
	static FocusedState s;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < 90) return TRUE;
	if (!s.start)
	{
		Coord3D other{};
		if (!maverickStartPositionLoc(m_player->getMpStartIndex(), &s.home) || !maverickStartPositionLoc(enemy->getMpStartIndex(), &other))
		{ printf("GX_QA_ERROR %u no-start-position\n", now); return TRUE; }
		s.center = ground(maverickComputeOffsetToward(other, s.home, buster ? 250.0f : 900.0f));
		s.start = now;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject()) s.baseline.push_back(o->getID());
		m_baseCenter = s.home;
		m_baseCenterSet = TRUE;
		m_baseRadius = 450.0f;
		if (buster)
		{
			if (const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade("Upgrade_AmericaBunkerBusters"))
				m_player->addUpgrade(u, UPGRADE_STATUS_COMPLETE);
		}
	}
	const UnsignedInt elapsed = now - s.start;
	const Int me = m_player->getPlayerIndex();
	if (hijack)
	{
		// 5 trajectories x 4 initial distances x 2 approach sides, with
		// the real Dozer and Hijacker locomotors and capture collision.
		// Construction uses the same BuildAssistant path as a playable AI.
		const UnsignedInt period=hijackDetector?1830u:1800u;
		const Int trial=Int(elapsed/period), tick=Int(elapsed%period)-(hijackDetector?30:0);
		// Let destroyed structures release their pathfinder footprints before
		// the next detector trial. This prevents the last outcome changing
		// the next canonical setup's legality.
		if (hijackDetector && tick<0)
		{
			if (tick==-30)
			{
				clear(s);
				if (s.trial<0)
					for (ObjectID id:s.baseline)
						if (Object *o=get(id))
							if (o->getControllingPlayer()==enemy && o->isKindOf(KINDOF_DOZER)) TheGameLogic->destroyObject(o);
			}
			return TRUE;
		}
		const Int lastTick=hijackDetector?1798:Int(period)-2;
		if (trial>=(hijackDetector?12:40)) return TRUE;
		const Int defenseKind=trial%3;
		const Int motion=hijackDetector?0:trial%5;
		const Int distance=hijackDetector?(defenseKind==0?360:defenseKind==1?550:160)+20*((trial/3)%2):120+120*((trial/5)%4);
		const Int flank=hijackDetector?(trial/6?1:-1):(trial/20?1:-1);
		const Bool china=enemy->getSide().startsWith("China");
		Coord3D other;
		if (!maverickStartPositionLoc(enemy->getMpStartIndex(),&other)) return TRUE;
		const Real length=max(1.0f,WWMath::Sqrtf(wingDist(s.home,other)));
		const Real dx=(other.x-s.home.x)/length,dy=(other.y-s.home.y)/length;
		const Coord3D at=ground({s.home.x+dx*850.0f,s.home.y+dy*850.0f,0});
		auto offset = [&](Real forward,Real lateral) {
			return ground({at.x+dx*forward-dy*lateral,at.y+dy*forward+dx*lateral,0});
		};
		if (s.trial!=trial)
		{
			clear(s);
			if (s.trial<0)
				for (ObjectID id:s.baseline)
					if (Object *o=get(id))
						if (o->getControllingPlayer()==enemy && o->isKindOf(KINDOF_DOZER)) TheGameLogic->destroyObject(o);
			s.trial=trial;
			m_earlyFootProgressFrame=0;m_earlyFootGoal={};m_earlyFootProgressPos={};
			m_earlyFootAmbushSupply=INVALID_ID;m_earlyFootAmbushUntil=0;m_earlyFootAmbushPoint={};
			m_earlyFootTrackActor=INVALID_ID;m_earlyFootTrackTarget=INVALID_ID;m_earlyFootSeenFrame=0;
			Object *thief=spawn(s,m_player,"Slth_GLAInfantryHijacker",at);
			Object *dozer=spawn(s,enemy,china?"Tank_ChinaVehicleDozer":"AirF_AmericaVehicleDozer",
			                   offset(Real(distance),Real(flank)*70.0f),WWMath::Atan2f(dy,dx));
			if (!thief || !dozer || !dozer->getAI()) {printf("GX_QA_ERROR %u hijack-spawn\n",now);return TRUE;}
			s.lead=thief->getID();s.bus=dozer->getID();s.tunnel=INVALID_ID;
			if (hijackDetector)
			{
				if (!china) {printf("GX_QA_ERROR %u hijack-detector-needs-china\n",now);return TRUE;}
				const ThingTemplate *power=TheThingFactory->findTemplate("Tank_ChinaPowerPlant");
				Object *plant=nullptr;
				for (Real side:{220.0f,-220.0f,320.0f,-320.0f})
				{
					Coord3D pos=ground({other.x-dx*220.0f-dy*side,other.y-dy*220.0f+dx*side,0});
					if (!power || TheBuildAssistant->isLocationLegalToBuild(&pos,power,0.0f,BuildAssistant::NO_OBJECT_OVERLAP,dozer,enemy)!=LBC_OK) continue;
					plant=spawn(s,enemy,"Tank_ChinaPowerPlant",pos);if (plant) break;
				}
				if (!plant) printf("GX_QA_ERROR %u hijack-detector-power-%d\n",now,trial);
				const Real forward=defenseKind==0?distance*0.5f:defenseKind==1?distance*0.5f:Real(distance);
				const Real side=defenseKind==0?320.0f:defenseKind==1?70.0f:250.0f;
				const ThingTemplate *type=TheThingFactory->findTemplate("Tank_ChinaGattlingCannon");
				Object *detector=nullptr;
				for (Real delta:{0.0f,15.0f,-15.0f})
				{
					Coord3D pos=offset(forward,(side+delta)*flank);
					if (!type || TheBuildAssistant->isLocationLegalToBuild(&pos,type,0.0f,BuildAssistant::NO_OBJECT_OVERLAP,dozer,enemy)!=LBC_OK) continue;
					detector=spawn(s,enemy,"Tank_ChinaGattlingCannon",pos);if (detector) break;
				}
				if (!detector) printf("GX_QA_ERROR %u hijack-detector-spawn-%d\n",now,trial);
				else printf("GX_QA_HIJACK_DEFENSE %u %d %d %d %d %.1f %.1f\n",now,me,trial,defenseKind,int(detector->getID()),detector->getPosition()->x,detector->getPosition()->y);
			}
			if (motion==4)
			{
				const ThingTemplate *type=TheThingFactory->findTemplate(china?"Tank_ChinaPowerPlant":"AirF_AmericaPowerPlant");
				Object *site=nullptr;
				if (type)
					for (Real side:{180.0f,280.0f,-200.0f})
					{
						Coord3D p=offset(Real(distance)+250.0f,side*flank);
						if (TheBuildAssistant->isLocationLegalToBuild(&p,type,0.0f,BuildAssistant::NO_OBJECT_OVERLAP,dozer,enemy)!=LBC_OK) continue;
						enemy->getMoney()->deposit(type->calcCostToBuild(enemy));
						site=TheBuildAssistant->buildObjectNow(dozer,type,&p,0.0f,enemy);
						if (site) break;
					}
				if (!site) printf("GX_QA_ERROR %u hijack-construction-%d\n",now,trial);
				else {s.tunnel=site->getID();s.objects.push_back(site->getID());}
			}
			printf("GX_QA_HIJACK_CASE %u %d %d %d %d %d %d %d %d\n",now,me,trial,motion,distance,flank,int(s.lead),int(s.bus),int(s.tunnel));
		}
		Object *thief=get(s.lead),*dozer=get(s.bus),*site=get(s.tunnel);
		const Bool alive=thief && !thief->isEffectivelyDead();
		const Bool targetAlive=dozer && !dozer->isEffectivelyDead();
		const Bool captured=targetAlive && dozer->getControllingPlayer()==m_player;
		if (tick==1 && targetAlive && !captured && motion>0 && motion<4)
		{
			Coord3D destination=motion==1?offset(-250.0f,Real(flank)*70.0f):
			                    motion==2?offset(Real(distance),Real(-flank)*400.0f):
			                    offset(Real(distance)+420.0f,Real(flank)*70.0f);
			dozer->getAI()->aiMoveToPosition(&destination,CMD_FROM_AI);
		}
		if (hijackDetector && tick==30)
			printf("GX_QA_HIJACK_DEFENSE_POWER %u %d %d %d %d\n",now,me,trial,int(enemy->getEnergy()->getProduction()),int(enemy->getEnergy()->getConsumption()));
		if (alive && targetAlive && !captured && tick%30==15) doOpeningHijack(thief);
		if ((tick%15==10 || tick==lastTick) && targetAlive)
		{
			AIUpdateInterface *ai=alive?thief->getAI():nullptr;
			const Coord3D tp=alive?*thief->getPosition():at, dp=*dozer->getPosition();
			printf("GX_QA_HIJACK_STATE %u %d %d %d %d %d %d %d %d %d %.1f %.1f %.1f %.1f %d %d %d\n",
			       now,me,trial,int(alive),int(captured),int(targetAlive),
			       int(alive && maverickKnowsAbout(dozer,me)),int(alive && TheActionManager->canHijackVehicle(thief,dozer,CMD_FROM_AI)),
			       int(ai && ai->getEnterTarget()==dozer),int(ai && ai->isMoving()),tp.x,tp.y,dp.x,dp.y,
			       int(dozer->getAI() && dozer->getAI()->isMoving()),int(alive && detectorNear(tp,350.0f)),
			       int(site && !site->isEffectivelyDead() && site->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION)));
		}
		if (tick==lastTick)
			printf("GX_QA_HIJACK_END %u %d %d %d %d %d\n",now,me,trial,int(captured),int(alive),int(targetAlive));
		return TRUE;
	}
	if (demo)
	{
		// A controlled delivery with four real passengers, two power
		// plants and two economic vehicles. No scripted dismounts, kills
		// or weapon upgrades: the regular raid controller must do them.
		if (s.trial<0)
		{
			s.trial=0;
			Coord3D enemyStart;
			if (!maverickStartPositionLoc(enemy->getMpStartIndex(),&enemyStart)) return TRUE;
			const Real length=max(1.0f,WWMath::Sqrtf(wingDist(s.home,enemyStart)));
			const Real dx=(enemyStart.x-s.home.x)/length,dy=(enemyStart.y-s.home.y)/length;
			Coord3D at=ground({s.home.x+dx*850.0f,s.home.y+dy*850.0f,0});
			Object *car=spawn(s,m_player,"Slth_GLAVehicleTechnical",at,WWMath::Atan2f(dy,dx));
			if (!car || !car->getContain()) return TRUE;
			s.bus=car->getID();
			for (Int i=0;i<(salvage?0:4);++i)
			{
				Coord3D p=at;p.x+=30.0f+i*15.0f;
				Object *r=spawn(s,m_player,"Slth_GLAInfantryTerrorist",ground(p));
				if (r) car->getContain()->addToContain(r);
			}
			Coord3D p1=ground({at.x+dx*230.0f,at.y+dy*230.0f,0});
			Coord3D p2=ground({p1.x+dx*350.0f-dy*350.0f,p1.y+dy*350.0f+dx*350.0f,0});
			Object *first=salvage?nullptr:spawn(s,enemy,"AirF_AmericaPowerPlant",p1);
			Object *next=salvage?nullptr:spawn(s,enemy,"AirF_AmericaPowerPlant",p2);
			if (salvage)
			{
				m_demoRaidRide=car->getID();
				m_demoRaidDrop=s.home;
				m_demoRaidStart=now;
				m_demoRaidReleased=TRUE;
			}
			s.lead=first?first->getID():INVALID_ID;s.tunnel=next?next->getID():INVALID_ID;
			for (Int i=0;i<2;++i)
			{
				Coord3D p=ground({p2.x-dx*200.0f-dy*(180.0f+80.0f*i),p2.y-dy*200.0f+dx*(180.0f+80.0f*i),0});
				if (salvage) p=ground({at.x+dx*(130.0f+220.0f*i)-dy*60.0f,at.y+dy*(130.0f+220.0f*i)+dx*60.0f,0});
				Object *truck=spawn(s,enemy,"Tank_ChinaVehicleSupplyTruck",p);
				if (truck) s.jets[i]=truck->getID();
			}
			printf("GX_QA_DEMO_SETUP %u %d %d %d %d %d %d %d\n",now,me,int(s.bus),int(s.lead),int(s.tunnel),int(s.jets[0]),int(s.jets[1]),int(car->getContain()->getContainCount()));
		}
		doTechnicalRaids();
		doSalvage();
		if (elapsed%LOGICFRAMES_PER_SECOND==0)
		{
			Object *car=get(s.bus);
			Object *a=get(s.lead),*b=get(s.tunnel);
			Bool alive=car && !car->isEffectivelyDead();
			printf("GX_QA_DEMO_STATE %u %d %d %d %d %d %d %d\n",now,me,int(s.bus),int(alive),
			    alive?car->getContain()->getContainCount():0,int(a && !a->isEffectivelyDead()),int(b && !b->isEffectivelyDead()),
			    alive?(car->testWeaponSetFlag(WEAPONSET_CRATEUPGRADE_TWO)?2:car->testWeaponSetFlag(WEAPONSET_CRATEUPGRADE_ONE)?1:0):0);
		}
		return TRUE;
	}
	if (oil)
	{
		// Janis's Defcon 6 game (21/12/2026): four of our infantry beside two enemy-held oil derricks. From 5 s
		// one is sent to capture the far derrick and one the near one, repeated every half second like the
		// AI's recapture loop; the other two only stand there. At 20 s an enemy Rebel walks in. Units, weapons,
		// capturing and target acquisition are real; nothing is ordered to attack.
		if (s.trial < 0)
		{
			s.trial = 0;
			if (const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade("Upgrade_InfantryCaptureBuilding"))
				m_player->addUpgrade(u, UPGRADE_STATUS_COMPLETE);
			Coord3D other;
			if (!maverickStartPositionLoc(enemy->getMpStartIndex(), &other)) return TRUE;
			const Real length = max(1.0f, WWMath::Sqrtf(wingDist(s.home, other)));
			const Real dx = (other.x - s.home.x) / length, dy = (other.y - s.home.y) / length;
			Object *a = spawn(s, enemy, "TechOilDerrick", ground({s.home.x + dx * 450.0f, s.home.y + dy * 450.0f, 0}));
			Object *b = spawn(s, enemy, "TechOilDerrick", ground({s.home.x + dx * 450.0f - dy * 220.0f, s.home.y + dy * 450.0f + dx * 220.0f, 0}));
			s.lead = a ? a->getID() : INVALID_ID;
			s.tunnel = b ? b->getID() : INVALID_ID;
			ObjectID crew[4] = {INVALID_ID, INVALID_ID, INVALID_ID, INVALID_ID};
			for (Int i = 0; i < 4; ++i)
			{
				Object *o = spawn(s, m_player, "ChinaInfantryRedguard",
				    ground({s.home.x + dx * 340.0f + dy * (30.0f * i - 45.0f), s.home.y + dy * 340.0f - dx * (30.0f * i - 45.0f), 0}));
				if (o) crew[i] = o->getID();
			}
			s.jets[0] = crew[0];
			s.jets[1] = crew[1];
			printf("GX_QA_OIL_SETUP %u %d %d %d %d %d %d %d\n", now, me, int(s.lead), int(s.tunnel),
			       int(crew[0]), int(crew[1]), int(crew[2]), int(crew[3]));
		}
		if (elapsed >= 150 && elapsed % 15 == 0)
			for (Int k = 0; k < 2; ++k)
			{
				Object *unit = get(s.jets[k]);
				Object *target = get(k == 0 ? s.tunnel : s.lead);
				if (!unit || unit->isEffectivelyDead() || !target || target->isEffectivelyDead() || target->getControllingPlayer() == m_player)
					continue;
				const SpecialAbilityUpdate *active = unit->findSpecialAbilityUpdate(SPECIAL_INFANTRY_CAPTURE_BUILDING);
				if (active && active->getActiveTargetID() == target->getID())
					continue;
				SpecialPowerModuleInterface *power = unit->findSpecialPowerModuleInterface(SPECIAL_INFANTRY_CAPTURE_BUILDING);
				if (power && TheActionManager->canCaptureBuilding(unit, target, CMD_FROM_AI))
				{
					power->doSpecialPowerAtObject(target, 0);
					printf("GX_QA_OIL_ORDER %u %d %d %d\n", now, me, int(unit->getID()), int(target->getID()));
				}
			}
		if (elapsed == 600)
			if (Object *a = get(s.lead))
			{
				Object *rebel = spawn(s, enemy, "GLAInfantryRebel", ground(maverickComputeOffsetToward(*a->getPosition(), s.home, -160.0f)));
				s.bus = rebel ? rebel->getID() : INVALID_ID;
				printf("GX_QA_OIL_ENEMY %u %d %d\n", now, me, int(s.bus));
			}
		if (elapsed % 30 == 0)
		{
			const Object *a = get(s.lead), *b = get(s.tunnel), *r = get(s.bus);
			printf("GX_QA_OIL_STATE %u %d %d %d %d %d %d\n", now, me,
			       a && !a->isEffectivelyDead() ? a->getControllingPlayer()->getPlayerIndex() : -1, int(a && !a->isEffectivelyDead()),
			       b && !b->isEffectivelyDead() ? b->getControllingPlayer()->getPlayerIndex() : -1, int(b && !b->isEffectivelyDead()),
			       int(r && !r->isEffectivelyDead()));
		}
		return TRUE;
	}
	if (buster)
	{
		// Five order delays x three distances x two cargo mixes x three formations. Fresh objects
		// on each trial; the physics, weapon damage and bunker ejection are real.
		const UnsignedInt period = 900;
		const Int trial = Int(elapsed / period);
		const UnsignedInt tick = elapsed % period;
		if (trial >= 90) return TRUE;
		const Int delays[] = {15, 30, 39, 48, 60};
		const Int distances[] = {500, 850, 1200};
		const Int firstSplit[] = {30, 39, 39, 48, 48};
		const Int secondSplit[] = {60, 60, 72, 72, 84};
		const Int delay = confirm ? (adaptive && trial % 5 < 2 ? 48 : 39) : split ? firstSplit[trial % 5] : delays[trial % 5];
		const Int secondDelay = confirm ? 72 : split ? secondSplit[trial % 5] : delay;
		const Int confirmDistances[] = {400, 600, 850, 1100, 1400};
		const Int preferredDistances[] = {850, 950, 1100, 1250, 1400};
		const Int distance = preferredStage ? preferredDistances[trial % 5] : confirm ? confirmDistances[trial % 5] : distances[(trial / 5) % 3];
		const Int mix = confirm ? (trial / 5) % 3 : (trial / 15) % 2;
		const Int variant = confirm ? trial / 15 : trial / 30;
		const UnsignedInt release = confirm ? 75 + variant * 9 : 90 + variant * 15;
		if (s.trial != trial)
		{
			clear(s);
			s.trial = trial;
			Coord3D target = s.center;
			Object *tunnel = spawn(s, enemy, "GLATunnelNetwork", target);
			if (!tunnel || !tunnel->getContain()) return TRUE;
			s.tunnel = tunnel->getID();
			for (Int i = 0; i < (mix == 2 ? 6 : 4); ++i)
			{
				Coord3D p = target; p.x += 45.0f + 20.0f * i;
				Object *unit = spawn(s, enemy, mix && i >= 2 ? "GLAVehicleQuadCannon" : "GLATankScorpion", ground(p));
				if (unit) tunnel->getContain()->addToContain(unit);
			}
			// Exact approach distances, bounded to the map. The generic offset
			// helper caps movement at 80% of the distance to its second point.
			// Confirmation mirrors production's minimum 650-unit rally rule.
			const Real length = max(1.0f, WWMath::Sqrtf(wingDist(target, s.home)));
			const Real stageDistance = confirm ? max(650.0f, Real(distance)) : Real(distance);
			Coord3D stage = {target.x + (s.home.x-target.x)*stageDistance/length,
			                 target.y + (s.home.y-target.y)*stageDistance/length,0};
			Region3D extent; TheTerrainLogic->getExtent(&extent);
			stage.x = max(extent.lo.x+100.0f,min(extent.hi.x-100.0f,stage.x));
			stage.y = max(extent.lo.y+100.0f,min(extent.hi.y-100.0f,stage.y));
			stage = ground(stage);
			Coord3D field = ground(maverickComputeOffsetToward(stage, s.home, 250.0f));
			spawn(s, m_player, "AirF_AmericaAirfield", field);
			const Real heading = WWMath::Atan2f(target.y - stage.y, target.x - stage.x);
			for (Int j = 0; j < 3; ++j)
			{
				Coord3D p = stage; p.x += (30.0f + variant * (confirm ? 6.0f : 20.0f)) * (j - 1); p.y += (25.0f + variant * (confirm ? 3.0f : 12.0f)) * (1 - j); p.z += 80.0f;
				Object *jet = spawn(s, m_player, j == 0 ? "AirF_AmericaJetStealthFighter" : "AirF_AmericaJetRaptor", p, heading);
				if (!jet || !jet->getAI()) continue;
				if (!j) s.lead = jet->getID(); else s.jets[j-1] = jet->getID();
				Coord3D hold = stage;
				jet->getAI()->aiMoveToPosition(&hold, CMD_FROM_AI);
			}
			printf("GX_QA_CASE %u %d %d %d %d %d %d %d %d %d\n", now, me, trial, delay, distance, mix, int(s.tunnel), int(tunnel->getContain()->getContainCount()), variant, secondDelay);
		}
		Object *target = get(s.tunnel);
		if (tick == release && wingFinished(target))
			if (Object *jet = get(s.lead))
			{
				jet->getAI()->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
				printf("GX_BUSTER_LEAD %u %d %d %d %.0f %.0f %.0f\n", now, me, int(s.lead), int(s.tunnel), jet->getPosition()->x, jet->getPosition()->y, WWMath::Sqrtf(wingDist(*jet->getPosition(),*target->getPosition())));
			}
		if (wingFinished(target))
			for (Int j = 0; j < 2; ++j)
				if (tick == release + UnsignedInt(j ? secondDelay : delay))
				if (Object *jet = get(s.jets[j]))
				{
					jet->getAI()->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
					printf("GX_BUSTER_FOLLOW %u %d %d %d %u\n", now, me, int(s.jets[j]), int(s.tunnel), now);
				}
		if (tick == period-2)
			printf("GX_QA_END %u %d %d %d\n", now, me, trial, int(target && !target->isEffectivelyDead()));
	}
	else
	{
		// Start a fresh bus with a nearby crew; later simulate a reclaimed
		// sniped bus using the actual KILLPILOT damage path (no sniper aiming fixture).
		if (s.trial < 0)
		{
			s.trial = 0;
			Coord3D at = ground(maverickComputeOffsetToward(s.home, s.center, 850.0f));
			Object *b = spawn(s, m_player, "Slth_GLAVehicleBattleBus", at);
			if (!b) return TRUE;
			s.bus = b->getID();
			for (Int j = 0; j < 8; ++j)
			{
				Coord3D p = at; p.x += (j % 4) * 35.0f - 50.0f; p.y += 90.0f + (j / 4) * 35.0f;
				spawn(s,m_player,"Slth_GLAInfantryTunnelDefender",ground(p));
			}
			printf("GX_QA_BUS %u %d initial %d\n",now,me,int(s.bus));
		}
		if (elapsed == 600)
		{
			Object *b = get(s.bus);
			if (!b || b->isEffectivelyDead()) { printf("GX_QA_ERROR %u bus-lost-before-combat\n",now); return TRUE; }
			Coord3D at = ground(*b->getPosition());
			for (Int j = 0; j < 4; ++j)
			{
				Coord3D p = at; p.x += 65.0f + j*45.0f;
				spawn(s,m_player,"GLATankScorpion",ground(p));
			}
			for (Int j = 0; j < 2; ++j)
			{
				Coord3D p = maverickComputeOffsetToward(at,s.center,325.0f); p.y += j*70.0f;
				spawn(s,enemy,"AirF_AmericaVehicleHumvee",ground(p));
			}
			printf("GX_QA_BUS %u %d combat %d\n",now,me,int(s.bus));
		}
		if (elapsed == 1500)
			if (Object *b = get(s.bus))
				if (!b->isEffectivelyDead() && b->getContain())
				{
					DamageInfo damage;
					damage.in.m_damageType = DAMAGE_KILLPILOT;
					damage.in.m_amount = 1.0f;
					damage.in.m_sourcePlayerMask = enemy->getPlayerMask();
					b->attemptDamage(&damage);
					printf("GX_QA_BUS %u %d sniped %d\n",now,me,int(s.bus));
					printf("GX_QA_SNIPED %u %d %d %d %d\n",now,me,int(s.bus),int(b->isDisabledByType(DISABLED_UNMANNED)),int(b->getContain()->getContainCount()));
				}
		if (elapsed >= 1500)
		{
			manEmptyVehicles();
			if (Object *b = get(s.bus))
				if (s.trial == 0 && b->getControllingPlayer() == m_player && !b->isDisabledByType(DISABLED_UNMANNED))
				{
					s.trial = 1;
					printf("GX_QA_BUS %u %d reclaimed %d\n",now,me,int(s.bus));
				}
		}
		// After the actual pilot kill/recrew, supply a second mobile fight.
		if (elapsed == 2100)
			if (Object *b = get(s.bus))
				if (!b->isEffectivelyDead())
				{
					for (Int j = 0; j < 2; ++j)
					{
						Coord3D p = maverickComputeOffsetToward(*b->getPosition(), s.center, 325.0f);
						p.y += j * 70.0f;
						spawn(s, enemy, "AirF_AmericaVehicleHumvee", ground(p));
					}
					printf("GX_QA_BUS %u %d second-combat %d\n", now, me, int(s.bus));
				}
		doBattleBuses(TRUE);
	}
	return TRUE;
}
