/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// AIPlayerRaptorTargeting.cpp - aircraft classification and opportunistic sorties.
#include "PreRTS.h"
#include "MaverickAI.h"
#include "GameLogic/Module/PointDefenseLaserUpdate.h"

using namespace MaverickAI;

// GeneralsX @feature Codex 20/12/2026 Prioritize combat helicopters over passing jets and power aircraft.
// Retail helicopters have this death behavior; the name checks cover variants that do not.
Bool MaverickAI::wingIsHelicopter(const Object *target)
{
	const ThingTemplate *type = target->getTemplate();
	const AsciiString name = type->getName();
	return target->isKindOf(KINDOF_AIRCRAFT) &&
	       (maverickTemplateHasModule(type, "HelicopterSlowDeathBehavior") ||
	        strstr(name.str(), "VehicleHelix") || strstr(name.str(), "VehicleComanche") ||
	        strstr(name.str(), "VehicleChinook"));
}

Bool MaverickAI::wingEligibleTarget(const Object *target)
{
	return !target->isKindOf(KINDOF_AIRCRAFT) || wingIsHelicopter(target);
}

// Known overlapping missile defenses make a Chinook a poor independent target.
// No speculative hit-rate state or changes to recorded game state are required.
// GeneralsX @feature Codex 21/12/2026 Read actual missile-defense module radii.
Real MaverickAI::wingLaserRange(const ThingTemplate *type)
{
	Real range = 0.0f;
	const auto &modules = type->getBehaviorModuleInfo();
	for (Int i = 0; i < modules.getCount(); ++i)
		if (modules.getNthName(i) == "PointDefenseLaserUpdate")
			if (const auto *data = static_cast<const PointDefenseLaserUpdateModuleData *>(modules.getNthData(i)))
				range = max(range, data->m_scanRange);
	return range;
}

Bool MaverickAI::wingLaserCovered(const Object *target, const Player *player)
{
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o != target && !o->isEffectivelyDead() && !o->isContained() &&
		    player->getRelationship(o->getTeam()) == ENEMIES &&
		    maverickKnowsAbout(o, player->getPlayerIndex()) &&
		    wingDist(*o->getPosition(), *target->getPosition()) < sqr(wingLaserRange(o->getTemplate())))
			return TRUE;
	return FALSE;
}

// A depleted jet only uses its remaining missiles on a nearby, killable target.
// Keep multi-jet damage calculations and assembly exclusively for full loads.
Object *MaverickAI::wingPartialTarget(Object *jet, Player *player, Object *const *guns, Int gunCount, Bool routes)
{
	Weapon *weapon = jet->getCurrentWeapon();
	if (!weapon || !weapon->getRemainingAmmo() || gunCount >= 64)
		return nullptr;
	const Coord3D &from = *jet->getPosition();
	Object *best = nullptr;
	Real bestScore = 0.0f;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || o->isContained() || o->isKindOf(KINDOF_PROJECTILE) ||
		    o->isKindOf(KINDOF_DRONE) || o->isKindOf(KINDOF_HARVESTER) ||
		    player->getRelationship(o->getTeam()) != ENEMIES || !maverickKnowsAbout(o, player->getPlayerIndex()) ||
		    !wingEligibleTarget(o) || TheGameLogic->isNoRushProtected(o, player) ||
		    (!o->isKindOf(KINDOF_CAN_ATTACK) && !o->isKindOf(KINDOF_STRUCTURE)))
			continue;
		const Real distance = wingDist(from, *o->getPosition());
		const BodyModuleInterface *body = o->getBodyModule();
		if (distance > sqr(1100.0f) || !body || body->getHealth() <= 0.0f ||
		    jet->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, o, CMD_FROM_AI) < ATTACKRESULT_POSSIBLE_AFTER_MOVING ||
		    weapon->estimateWeaponDamage(jet, o) * weapon->getRemainingAmmo() < body->getHealth() ||
		    maverickTemplateHasModule(o->getTemplate(), "PointDefenseLaserUpdate") || wingLaserCovered(o, player))
			continue;
		if (routes && !wingLegSeen(player->getPlayerIndex(), from, *o->getPosition()))
			continue;
		Bool unsafe = FALSE;
		for (Int i = 0; i < gunCount && !unsafe; ++i)
			unsafe = guns[i] != o && wingRouteUnsafe(from, *o->getPosition(), *guns[i]->getPosition(), routes);
		if (unsafe)
			continue;
		Bool inbound = FALSE;
		for (Object *ally = TheGameLogic->getFirstObject(); ally && !inbound; ally = ally->getNextObject())
		{
			if (ally->getControllingPlayer() != player && player->getRelationship(ally->getTeam()) != ALLIES)
				continue;
			inbound = ally->getAI() && ally->isKindOf(KINDOF_AIRCRAFT) && ally->getAI()->getCurrentVictim() == o;
			if (auto projectile = ally->getProjectileUpdateInterface())
				inbound = inbound || projectile->projectileTargetID() == o->getID();
		}
		if (inbound)
			continue;
		const Real score = Real(o->getTemplate()->calcCostToBuild(player)) - WWMath::Sqrtf(distance) * 0.15f;
		if (score > bestScore)
		{
			bestScore = score;
			best = o;
		}
	}
	return best;
}


// GeneralsX @refactor Codex 20/12/2026 Separate target selection and dispatch from aircraft readiness and patrol.
void AIPlayer::wingTargetSortie(Object **flight, Int ready, Object *bomber, Int fighters, Object **aa, Int guns,
                                const ObjectID *groundTargets, Int engaged, const ObjectID *missions, Int missionCount,
                                Bool watching)
{
	const Bool own = raptorWing();
	const Bool formation = own || TheGameLogic->usesWingFormation();
	const Bool coordinated = own || TheGameLogic->usesWingCoordination();
	const Bool tactics = own || TheGameLogic->usesWingTactics();
	const Bool support = own || TheGameLogic->usesWingSupport();
	const Bool routes = own || TheGameLogic->usesWingRoutes();
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	const Bool laserJets = TheGameLogic->followsAIRules(AI_RULES_FIELD_FIXES) && m_player->getSide() == "AmericaAirForceGeneral";
	// GeneralsX @tweak ClaudeCode 20/12/2026 Janis: enemies at an ally's base or beside our team's units are as close
	// as those at our own; a War Factory gets enough Raptors to surely fall (three at full health), all leaving
	// together, two factories at once when six are gathered.
	const Bool strikes = laserJets && TheGameLogic->followsAIRules(AI_RULES_RAPTOR_STRIKES);
	const Bool smart = TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES);
	const Bool forward = TheGameLogic->followsAIRules(AI_RULES_FORWARD_STAGING);
	const Coord3D rally = wingRallyPoint();
	auto clearLeg = [&](const Coord3D &start, const Coord3D &end, const Object *victim) {
		for (Int i = 0; i < guns; ++i)
			if (aa[i] != victim && wingRouteUnsafe(start, end, *aa[i]->getPosition(), routes))
				return false;
		return guns < 64;
	};
	Coord3D turn = {};
	Bool routed = FALSE;
	Object *best = nullptr;
	Real bestScore = 0;
	Int required = 0;
	Int assembled = 0;
	if (support)
		for (Int i = 0; i < ready; ++i)
			if (wingDist(*flight[i]->getPosition(), rally) <= sqr(155.0f))
				++assembled;
	Bool bust = FALSE;
	Bool bestUrgent = FALSE, bestFactory = FALSE;
	Int saveFor = 0;
	Bool waitFactory = FALSE;
	Object *factories[8];
	Int factoryNeed[8];
	Real factoryScore[8];
	Int factoryCount = 0;
	const auto upgrade = TheUpgradeCenter->findUpgrade("Upgrade_AmericaBunkerBusters");
	// From 173 the own wing also guards the base entrance, and detours stay inside maps of any size.
	const Bool homeWing = own && TheGameLogic->followsAIRules(AI_RULES_HOME_WING);
	const Coord3D entrance = homeWing ? wingEntrance() : m_wingPocket;
	// From 174 the guns that turned a sortie back count while hidden. Seen ones are already in aa.
	Coord3D hidden[hiddenGunSlots];
	ObjectID hiddenID[hiddenGunSlots];
	Int hiddenGuns = 0;
	if (TheGameLogic->followsAIRules(AI_RULES_GUN_MEMORY))
		for (HiddenGun &memory : m_hiddenGuns)
		{
			if (memory.gun == INVALID_ID)
				continue;
			const Object *gun = TheGameLogic->findObjectByID(memory.gun);
			if (now >= memory.until || !gun || gun->isEffectivelyDead() || m_player->getRelationship(gun->getTeam()) != ENEMIES)
			{
				memory = HiddenGun();
				continue;
			}
			Bool seen = FALSE;
			for (Int i = 0; i < guns && !seen; ++i)
				seen = aa[i] == gun;
			if (seen)
				continue;
			hiddenID[hiddenGuns] = memory.gun;
			hidden[hiddenGuns++] = memory.pos;
		}
	// Guns our armies already fight, and where those armies are (wingFronts).
	Bool busy[64] = {};
	Coord3D front[128];
	Int fronts = 0;
	if (TheGameLogic->followsAIRules(AI_RULES_FIELD_FIXES))
		wingFronts(m_player, m_baseCenter, aa, guns, busy, front, &fronts);
	// From 176 the wing only flies where it sees the whole way, and favours enemies at its allies' bases.
	const Bool seenRoute = formation && TheGameLogic->followsAIRules(AI_RULES_SEEN_ROUTE);
	const Int me = m_player->getPlayerIndex();
	Coord3D allyBases[MAX_PLAYER_COUNT];
	Int allies = 0;
	for (Int i = 0; seenRoute && i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p != m_player && p->isPlayableSide() && p->isPlayerActive() &&
		    m_player->getRelationship(p->getDefaultTeam()) == ALLIES && maverickStartPositionLoc(p->getMpStartIndex(), &allyBases[allies]))
			++allies;
	}
	Real edgeX = 3400.0f, edgeY = 3400.0f;
	if (homeWing)
	{
		Region3D extent;
		TheTerrainLogic->getExtent(&extent);
		edgeX = extent.hi.x - 100.0f;
		edgeY = extent.hi.y - 100.0f;
	}
	// Oil fields matter to every team; other maps have no fixed landmarks for them.
	Coord3D oilFields[16];
	Int derricks = 0;
	for (Object *o = TheGameLogic->getFirstObject(); own && o && derricks < 16; o = o->getNextObject())
		if (o->isKindOf(KINDOF_TECH_BUILDING) && o->getTemplate()->getName() == "TechOilDerrick")
			oilFields[derricks++] = *o->getPosition();
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || o->isContained() || o->isKindOf(KINDOF_PROJECTILE) ||
		    m_player->getRelationship(o->getTeam()) != ENEMIES || !maverickKnowsAbout(o, m_player->getPlayerIndex()) ||
		    TheGameLogic->isNoRushProtected(o, m_player))
			continue;
		const Coord3D &pos = *o->getPosition();
		if (o->isKindOf(KINDOF_DRONE) || (smart && !wingEligibleTarget(o)))
			continue;
		const Bool aircraft = o->isAirborneTarget() && o->isKindOf(KINDOF_AIRCRAFT);
		const Bool light = o->isKindOf(KINDOF_HARVESTER) || o->isKindOf(KINDOF_DOZER);
		const Bool tunnel =
		    o->isKindOf(KINDOF_STRUCTURE) && maverickTemplateHasModule(o->getTemplate(), "TunnelContain");
		const Bool antiAir = wingAA(o);
		// Only a Chinook on its way: Raptors were sent at one hovering over its base again and again without a hit.
		const Bool parked = strikes && strstr(o->getTemplate()->getName().str(), "Chinook") && !(o->getAI() && o->getAI()->isMoving());
		const Bool chinook = laserJets && strstr(o->getTemplate()->getName().str(), "Chinook") != nullptr &&
		    (smart ? !wingLaserCovered(o, m_player) : !parked);
		if (smart && strstr(o->getTemplate()->getName().str(), "Chinook") && !chinook)
			continue;
		const Int worth = laserJets && (!parked || (smart && chinook)) ? wingWorth(o) : 0;
		if (support && light && !chinook)
			continue;
		const Bool denyOil = support && o->isKindOf(KINDOF_TECH_BUILDING) && o->getTemplate()->getName() == "TechOilDerrick";
		const Bool production = support && o->isKindOf(KINDOF_STRUCTURE) &&
		    (o->isKindOf(KINDOF_FS_WARFACTORY) || o->isKindOf(KINDOF_FS_BARRACKS) ||
		     o->isKindOf(KINDOF_FS_SUPPLY_CENTER) || o->isKindOf(KINDOF_FS_BLACK_MARKET) ||
		     o->isKindOf(KINDOF_FS_SUPPLY_DROPZONE) || o->isKindOf(KINDOF_COMMANDCENTER));
		Int backers = 0;
		if (production || o->isKindOf(KINDOF_FS_AIRFIELD))
			for (Int i = 0; i < fronts && backers < 3; ++i)
				backers += wingDist(front[i], pos) < sqr(350.0f);
		const Bool backed = backers >= 3;
		if (!production && !denyOil && !aircraft && !light && !antiAir && !tunnel && !o->isKindOf(KINDOF_VEHICLE) &&
		    !o->isKindOf(KINDOF_FS_AIRFIELD) && !worth)
			continue;
		// An unfinished tunnel has no garrison to eject: let a normal
		// Raptor strike it rather than assemble and abort a Buster flight.
		const Bool unfinishedTunnel = forward && tunnel && !wingFinished(o);
		const Bool combo = tunnel && !unfinishedTunnel && bomber && upgrade && m_player->hasUpgradeComplete(upgrade);
		if (tunnel && !unfinishedTunnel && (watching || !combo))
			continue;
		const Bool urgent = wingDist(pos, m_wingPocket) < sqr(840.0f) || (homeWing && wingDist(pos, entrance) < sqr(600.0f));
		// Do not chase passing jets and cargo flights across the map.
		if (coordinated && aircraft && !urgent && !chinook)
			continue;
		if (routes && aircraft && strstr(o->getTemplate()->getName().str(), "JetRaptor") &&
		    wingDist(pos, m_wingPocket) > sqr(450.0f))
			continue;
		if (support && aircraft && !chinook && (!o->isKindOf(KINDOF_CAN_ATTACK) ||
		    (!urgent && !strstr(o->getTemplate()->getName().str(), "Helix") &&
		     !strstr(o->getTemplate()->getName().str(), "Comanche"))))
			continue;
		Bool oil = !own && (wingDist(pos, Coord3D{3020, 340, 0}) < sqr(680.0f) || wingDist(pos, Coord3D{300, 3160, 0}) < sqr(680.0f));
		for (Int i = 0; own && i < derricks && !oil; ++i)
			oil = wingDist(pos, oilFields[i]) < sqr(680.0f);
		if (TheGameLogic->isNoRushActive() && !urgent && !oil && !aircraft)
			continue;
		const AsciiString unitName = o->getTemplate()->getName();
		const Bool heavy = formation && o->isKindOf(KINDOF_VEHICLE) &&
		    (strstr(unitName.str(), "Overlord") || strstr(unitName.str(), "Emperor"));
		const Bool tank = formation && !heavy && !antiAir && o->isKindOf(KINDOF_VEHICLE) &&
		    (strstr(unitName.str(), "BattleMaster") || strstr(unitName.str(), "Battlemaster") ||
		     strstr(unitName.str(), "Crusader") || strstr(unitName.str(), "Paladin") ||
		     strstr(unitName.str(), "Scorpion") || strstr(unitName.str(), "Marauder") ||
		     strstr(unitName.str(), "DragonTank") || strstr(unitName.str(), "TankDragon"));
		Int need = (light || aircraft || tank) ? 1 : ((production || o->isKindOf(KINDOF_FS_AIRFIELD)) && !backed ? 4 : 2);
		auto body = o->getBodyModule();
		const Bool factory = strikes && worth && o->isKindOf(KINDOF_FS_WARFACTORY);
		if (worth && body)
			need = wingJetsFor(flight[0], o, chinook && !(smart && maverickTemplateHasModule(o->getTemplate(), "PointDefenseLaserUpdate")) ? 1 : 2,
			                   factory ? 1.1f : 0.85f);
		if (!support && !combo && body && body->getHealth() < 0.45f * body->getMaxHealth())
			need = 1;
		if (!support && antiAir && o->getVeterancyLevel() >= LEVEL_ELITE && need > 1)
			++need;
		Int inbound = 0;
		for (Int i = 0; i < missionCount; ++i)
			if (missions[i] == o->getID())
				++inbound;
		if (inbound && (combo || support))
			continue;
		need -= inbound;
		// A building worth the wing waits for jets still reloading, if the wing has them.
		const Bool shortOfJets = worth && need > ready && need <= min(6, fighters);
		if (need < 1 || (need > ready && !shortOfJets))
			continue;
		const Bool raid = coordinated && (production || o->isKindOf(KINDOF_FS_AIRFIELD)) && !backed && !worth;
		const Int allowedDanger = !smart && worth && o->isKindOf(KINDOF_FS_WARFACTORY) && ready > need ? 1 : 0;
		Int danger = 0;
		const Real length = max(1.0f, wingDist(pos, rally));
		for (Int i = 0; i < guns; ++i)
		{
			if (aa[i] == o || (!smart && busy[i]))
				continue;
			const Coord3D &gun = *aa[i]->getPosition();
			if (formation)
			{
				if (wingRouteUnsafe(rally, pos, gun, routes))
					++danger;
				continue;
			}
			const Real t = max(0.0f, min(1.0f, ((gun.x - rally.x) * (pos.x - rally.x) +
			                                    (gun.y - rally.y) * (pos.y - rally.y)) /
			                                       length));
			Coord3D approach = rally;
			approach.x += t * (pos.x - rally.x);
			approach.y += t * (pos.y - rally.y);
			if (wingDist(approach, gun) < sqr(raid ? 460.0f : (denyOil ? 410.0f : 255.0f)))
				++danger;
		}
		for (Int i = 0; i < hiddenGuns; ++i)
			if (hiddenID[i] != o->getID() && wingRouteUnsafe(rally, pos, hidden[i], routes))
				++danger;
		// A scout can reveal an exposed airfield before the fourth jet assembles.
		// Recheck the entire corridor on launch and do not repeat raids continuously.
		const Bool runway = tactics && o->isKindOf(KINDOF_FS_AIRFIELD);
		if (raid)
		{
			const Bool visible = o->getShroudedStatus(m_player->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR;
			if (danger || guns == 64)
			{
				if (runway && m_openRunway == o->getID())
					m_openRunway = INVALID_ID;
				continue;
			}
			if (runway && visible)
			{
				m_openRunway = o->getID();
				m_runwaySeen = now;
			}
			if ((!visible && !(runway && m_openRunway == o->getID() && now - m_runwaySeen <= 12 * second)) ||
			    ready < (runway ? 6 : 8) || assembled < 4 || (tactics && m_lastRaid && now - m_lastRaid < 30 * second))
				continue;
		}
		if (production && !worth && (danger || ready < (backed ? 2 : 6)))
			continue;
		if (denyOil && (!oil || danger || assembled < 2 || guns == 64 || ready < 4 ||
		                o->getShroudedStatus(m_player->getPlayerIndex()) > OBJECTSHROUD_PARTIAL_CLEAR ||
		                !wingOilBlocked(m_player, o)))
			continue;
		Coord3D candidate = {};
		Bool bypass = FALSE;
		if (routes && danger && need <= 2 && !combo && !aircraft && !denyOil &&
		    m_routeTarget == INVALID_ID && assembled >= need && guns < 64)
		{
			// Test both flanks of the direct course, shortest safe detour first.
			const Real range = WWMath::Sqrtf(length);
			const Real dx = (pos.x - rally.x) / range, dy = (pos.y - rally.y) / range;
			for (Real lateral : {420.0f, -420.0f, 690.0f, -690.0f, 950.0f, -950.0f})
			{
				candidate = Coord3D{rally.x + dx * range * 0.55f - dy * lateral,
				                    rally.y + dy * range * 0.55f + dx * lateral, 0};
				if (candidate.x < 100 || candidate.y < 100 || candidate.x > edgeX || candidate.y > edgeY ||
				    !clearLeg(rally, candidate, nullptr) || !clearLeg(candidate, pos, o) ||
				    (seenRoute && !urgent && (!wingLegSeen(me, rally, candidate) || !wingLegSeen(me, candidate, pos))))
					continue;
				danger = 0;
				bypass = TRUE;
				break;
			}
		}
		if (worth && laserJets && formation && danger <= allowedDanger && guns < 64 && assembled < need && o->getID() != m_routeTarget &&
		    !(seenRoute && !urgent && !wingLegSeen(me, rally, pos)))
		{
			saveFor = max(saveFor, worth);
			waitFactory = waitFactory || factory;
		}
		if (o->getID() == m_routeTarget || (formation && (danger > allowedDanger || guns == 64 || assembled < need)))
			continue;
		const Bool suppress = !formation && support && antiAir && ready >= 4;
		if (!urgent && danger > (suppress ? 4 : (isRushAI() ? 2 : 1)))
			continue;
		Bool atAlly = FALSE;
		for (Int i = 0; i < allies && !atAlly; ++i)
			atAlly = wingDist(pos, allyBases[i]) < sqr(840.0f);
		Int beside = 0;
		for (Int i = 0; strikes && i < fronts && beside < 2; ++i)
			beside += wingDist(front[i], pos) < sqr(450.0f);
		const Bool close = urgent || (strikes && (atAlly || beside >= 2));
		Int supporting = 0;
		for (Int j = 0; j < engaged; ++j)
			if (groundTargets[j] == o->getID())
				++supporting;
		const Real score = (heavy ? 240 : tank ? 152 : 0) + (supporting ? (antiAir ? 85 : 45) : backed ? 45 : 0) + (suppress ? 50 : 0) + (close ? 140 : 0) + (atAlly && !strikes ? 90 : 0) + (factory ? 70 : 0) + (oil && !denyOil ? 50 : 0) +
		                   (worth      ? worth
		                    : runway   ? 70
		                    : raid     ? 29
		                    : combo      ? 105
		                    : aircraft ? 95
		                    : antiAir  ? 80
		                    : production ? 32
		                    : light    ? 55
		                               : 35) -
		                   danger * 24 - WWMath::Sqrt(length) * 0.009f;
		if (factory && !bypass && factoryCount < 8 &&
		    flight[0]->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, o, CMD_FROM_AI) >= ATTACKRESULT_POSSIBLE_AFTER_MOVING &&
		    !(seenRoute && !urgent && !wingLegSeen(me, rally, pos)))
		{
			factories[factoryCount] = o;
			factoryNeed[factoryCount] = need;
			factoryScore[factoryCount++] = score;
		}
		if (score <= bestScore || flight[0]->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, o, CMD_FROM_AI) <
		                              ATTACKRESULT_POSSIBLE_AFTER_MOVING)
			continue;
		if (seenRoute && !urgent && !bypass && !wingLegSeen(me, rally, pos))
			continue;
		best = o;
		bestScore = score;
		routed = bypass;
		turn = candidate;
		required = need;
		bust = combo;
		bestUrgent = urgent;
		bestFactory = factory;
	}
	// Hold the gathered jets for that building rather than spending them one by one on lesser targets.
	if (best && saveFor > 0 && !bestUrgent && (bestScore < saveFor || waitFactory))
		best = nullptr;
	if (!best)
		return;
	if (formation)
	{
		Int staged = 0;
		for (Int i = 0; i < ready; ++i)
		{
			Object *jet = flight[i];
			if (!jet->isAirborneTarget() || wingDist(*jet->getPosition(), rally) > sqr(155.0f))
				continue;
			Bool safe = TRUE;
			for (Int j = 0; j < guns; ++j)
				if ((routed || aa[j] != best) && wingRouteUnsafe(*jet->getPosition(), routed ? turn : *best->getPosition(), *aa[j]->getPosition(), routes))
					safe = FALSE;
			if (safe)
				flight[staged++] = jet;
		}
		if (staged < required)
			return;
		ready = staged;
	}
	// Keep nearby urgent defenses immediate. Other coordinated strikes can
	// assemble farther forward over an allied anchor if the approach is safe.
	if (forward && !bust && !bestUrgent && !routed && formation && best->isKindOf(KINDOF_STRUCTURE) &&
	    now >= m_wingRallyUntil)
	{
		const Coord3D stage = chooseWingRally(*best->getPosition(), aa, guns, routes);
		if (wingDist(stage, rally) > sqr(200.0f))
		{
			m_wingRally = stage;
			m_wingRallyUntil = now + 30 * second;
			for (Int i = 0; i < ready; ++i) flight[i]->getAI()->aiMoveToPosition(&stage, CMD_FROM_AI);
			if (bomber && bomber->getAI()) bomber->getAI()->aiMoveToPosition(&stage, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_AIR_RALLY %u %d %d %.0f %.0f %d\n", now, m_player->getPlayerIndex(), int(best->getID()), stage.x, stage.y, ready);
			return;
		}
	}
	if (bust)
	{
		if (forward)
		{
			if (ready < 2 || !bomber || !bomber->getAI()) return;
			m_busterStage = chooseWingRally(*best->getPosition(), aa, guns, routes);
			m_wingRally = m_busterStage;
			m_wingRallyUntil = now + 35 * second;
			m_wingTunnel = best->getID();
			m_wingBomber = bomber->getID();
			m_busterLaunch = 0;
			m_wingImpact = 0;
			m_wingNext = now + 30 * second;
			bomber->getAI()->aiMoveToPosition(&m_busterStage, CMD_FROM_AI);
			for (Int i = 0; i < 2; ++i)
			{
				Int pick = i;
				for (Int j = i + 1; j < ready; ++j)
					if (wingDist(*flight[j]->getPosition(), m_busterStage) < wingDist(*flight[pick]->getPosition(), m_busterStage)) pick = j;
				Object *escort = flight[pick];
				flight[pick] = flight[i];
				flight[i] = escort;
				m_wingGuard[i] = escort->getID();
				Coord3D stage = m_busterStage;
				stage.y += 25.0f * (i + 1);
				escort->getAI()->aiMoveToPosition(&stage, CMD_FROM_AI);
			}
			if ((TheGameLogic->followsAIRules(AI_RULES_BUSTER_RESERVE) && !TheGameLogic->followsAIRules(AI_RULES_FAST_RAID_CREWS)) && ready >= 3 && now >= m_busterReserveUntil)
			{
				// Keep the ordinary two-jet strike; the nearest additional full
				// jet holds its weapons until a visible survivor can be targeted.
				Int pick = 2;
				for (Int j = 3; j < ready; ++j)
					if (wingDist(*flight[j]->getPosition(), m_busterStage) < wingDist(*flight[pick]->getPosition(), m_busterStage)) pick = j;
				m_busterReserveJet = flight[pick]->getID();
				m_busterReserveTarget = best->getID();
				m_busterReserveLead = m_wingBomber;
				m_busterReserveUntil = now + 45 * LOGICFRAMES_PER_SECOND;
				flight[pick]->getAI()->aiMoveToPosition(&m_busterStage, CMD_FROM_AI);
				if (TheGlobalData->m_aiTrace) printf("GX_BUSTER_RESERVE %u %d %d %d %d\n", now, m_player->getPlayerIndex(), int(m_busterReserveTarget), int(m_busterReserveLead), int(m_busterReserveJet));
			}
			if (TheGlobalData->m_aiTrace)
				printf("GX_BUSTER_STAGE %u %d %d %d %d %d %.0f %.0f\n", now, m_player->getPlayerIndex(),
				       int(best->getID()), int(m_wingBomber), int(m_wingGuard[0]), int(m_wingGuard[1]), m_busterStage.x, m_busterStage.y);
			m_strategy = "Bunker Buster assembly";
			return;
		}
		if (bomber->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, best, CMD_FROM_AI) <
		    ATTACKRESULT_POSSIBLE_AFTER_MOVING)
			return;
		bomber->getAI()->aiAttackObject(best, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		m_wingTunnel = best->getID();
		m_wingBomber = bomber->getID();
		if (best->getControllingPlayer()->getSide() == "GLAStealthGeneral" ||
			best->testStatus(OBJECT_STATUS_STEALTHED))
		{
			m_wingScanPos = *best->getPosition();
			m_wingScanTarget = best->getID();
			m_wingScanUntil = now + 18 * second;
		}
		// Bunker Busters eject the garrison roughly two seconds after
		// contact. Pair nearby jets so their salvos overlap that window.
		m_wingImpact = now + 2 * second;
		for (Int i = 0; i < 2; ++i)
		{
			Int pick = i;
			for (Int j = i + 1; j < ready; ++j)
			{
				if (wingDist(*flight[j]->getPosition(), *bomber->getPosition()) <
				    wingDist(*flight[pick]->getPosition(), *bomber->getPosition()))
					pick = j;
			}
			Object *escort = flight[pick];
			flight[pick] = flight[i];
			flight[i] = escort;
			m_wingGuard[i] = escort->getID();
		}
		// When the pair starts well ahead of or behind the leader, allow
		// one second of travel correction at normal speed (175 units/s).
		const Coord3D &exitPos = *best->getPosition();
		const Real gap = WWMath::Sqrtf(wingDist(*bomber->getPosition(),exitPos)) -
			0.5f * (WWMath::Sqrtf(wingDist(*flight[0]->getPosition(),exitPos)) +
			WWMath::Sqrtf(wingDist(*flight[1]->getPosition(),exitPos)));
		if (WWMath::Fabs(gap) > 175.0f)
			m_wingImpact = now + (gap > 0 ? 3 : 1) * second;
		if (smart)
		{
			// Stage escorts near the weapon-release position; wait for the actual ejection event.
			m_wingImpact = 0;
			m_wingNext = now + 45 * second;
			for (Int i = 0; i < 2; ++i)
			{
				const Weapon *weapon = flight[i]->getCurrentWeapon();
				const Real reach = weapon ? weapon->getAttackRange(flight[i]) : 250.0f;
				const Coord3D staging = maverickComputeOffsetToward(exitPos, *bomber->getPosition(), reach + 180.0f);
				Bool clear = TRUE;
				for (Int g = 0; g < guns; ++g)
					if (wingRouteUnsafe(*flight[i]->getPosition(), staging, *aa[g]->getPosition(), routes)) clear = FALSE;
				if (clear) flight[i]->getAI()->aiMoveToPosition(&staging, CMD_FROM_AI);
			}
		}
		m_strategy = "Bunker Busters";
		return;
	}
	// Prefer two jets already in formation. A distant wingman can arrive after
	// the first plane has taken the full volley from a Quad or Gatling.
	if (support && required == 2)
	{
		const Bool oilStrike = best->isKindOf(KINDOF_TECH_BUILDING);
		Real distance[32];
		Int first = -1, secondJet = -1;
		Real cost = 0;
		for (Int i = 0; i < ready; ++i)
		{
			distance[i] = -1;
			// The oil route was checked from the pocket with a 155-unit margin.
			if (oilStrike && wingDist(*flight[i]->getPosition(), rally) > sqr(155.0f))
				continue;
			if (flight[i]->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, best, CMD_FROM_AI) <
			    ATTACKRESULT_POSSIBLE_AFTER_MOVING)
				continue;
			distance[i] = WWMath::Sqrtf(wingDist(*flight[i]->getPosition(), *best->getPosition()));
			for (Int j = 0; j < i; ++j)
			{
				if (distance[j] < 0)
					continue;
				const Real shorter = min(distance[i], distance[j]);
				const Real longer = max(distance[i], distance[j]);
				const Real penalty = flight[i]->isAirborneTarget() == flight[j]->isAirborneTarget() ? 0.0f : 450.0f;
				const Real separation = coordinated ? WWMath::Sqrtf(wingDist(*flight[i]->getPosition(), *flight[j]->getPosition())) : 0;
				if (formation && (separation > 108.0f || longer - shorter > 45.0f))
					continue;
				const Real value = longer + (coordinated ? 5.0f : 3.0f) * (longer - shorter) + penalty +
				                   separation + (coordinated && !flight[i]->isAirborneTarget() ? 600.0f : 0.0f);
				if (first < 0 || value < cost)
				{
					first = j;
					secondJet = i;
					cost = value;
				}
			}
		}
		if (first < 0)
		{
			if (formation && ready >= 2)
			{
				Coord3D rendezvous = rally;
				rendezvous.x += (now / (3 * second)) % 2 ? 95.0f : -95.0f;
				for (Int i = 0; i < 2; ++i)
					flight[i]->getAI()->aiMoveToPosition(&rendezvous, CMD_FROM_AI);
			}
			return;
		}
		flight[0] = flight[first];
		flight[1] = flight[secondJet];
		ready = 2;
	}
	if (routed)
	{
		m_routeTurn = turn;
		m_routeTarget = best->getID();
		m_routeDeadline = now + 19 * second;
		for (Int i = 0; i < required; ++i)
		{
			m_routeJet[i] = flight[i]->getID();
			flight[i]->getAI()->aiMoveToPosition(&m_routeTurn, CMD_FROM_AI);
		}
		m_wingNext = now + second;
		return;
	}
	if (coordinated && (required == 4 || bestFactory))
	{
		Int staged = 0;
		for (Int i = 0; i < ready; ++i)
			if (wingDist(*flight[i]->getPosition(), rally) <= sqr(155.0f))
				flight[staged++] = flight[i];
		if (staged < required)
			return;
		ready = staged;
	}
	for (Int i = 0; i < required; ++i)
	{
		Int pick = i;
		for (Int j = i + 1; j < ready; ++j)
			if (wingDist(*flight[j]->getPosition(), *best->getPosition()) <
			    wingDist(*flight[pick]->getPosition(), *best->getPosition()))
				pick = j;
		Object *jet = flight[pick];
		flight[pick] = flight[i];
		flight[i] = jet;
		if (i == 1 && required == 2 && jet->isAirborneTarget() && flight[0]->isAirborneTarget())
		{
			const Real delta = WWMath::Sqrtf(wingDist(*jet->getPosition(), *best->getPosition())) -
			                   WWMath::Sqrtf(wingDist(*flight[0]->getPosition(), *best->getPosition()));
			if (!formation && delta > 35.0f)
			{
				m_wingPartner = flight[0]->getID();
				m_wingTarget = best->getID();
				m_wingLaunch = now + UnsignedInt(second * min(1.6f, delta / 175.0f));
			}
		}
		if (i == 0 && required == 2)
			continue;
		jet->getAI()->aiAttackObject(best, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	}
	if (required == 2 && m_wingPartner == INVALID_ID)
		flight[0]->getAI()->aiAttackObject(best, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	if (bestFactory)
		wingSecondFactory(m_player, flight + required, ready - required, factories, factoryNeed, factoryScore, factoryCount, best);
	if (tactics && required == 4)
		m_lastRaid = now;
	if (TheGlobalData->m_aiTrace)
	{
		Int supporting = 0;
		for (Int j = 0; j < engaged; ++j)
			if (groundTargets[j] == best->getID())
				++supporting;
		printf("GX_ORDER %u %d %d %s %d %d %.0f %.0f\n", now, m_player->getPlayerIndex(), int(best->getID()),
		       best->getTemplate()->getName().str(), required, supporting, best->getPosition()->x, best->getPosition()->y);
	}
	// Give both aircraft time to adopt the order before another target sweep.
	m_wingNext = now + (routes && required <= 2 ? second * 3 / 5 : coordinated ? (required == 4 || bestFactory ? 8 * second : 2 * second) :
	                    support && (required == 2 || ready >= 4) ? second / 2 : (isRushAI() ? second : 2 * second));
	m_strategy = "Raptor strike";
}
