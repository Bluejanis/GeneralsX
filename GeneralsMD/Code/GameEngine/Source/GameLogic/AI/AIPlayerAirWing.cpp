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

// AIPlayerAirWing.cpp /////////////////////////////////////////////////////////////////////////
// Air Force wing roles, supply, flanks and Raptor volleys.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"

using namespace MaverickAI;


// Include other Arms Dealers' queues so simultaneous team requests do not
// produce several detectors before the first one appears.
Bool AIPlayer::enoughWingAA(const ThingTemplate *unit) const
{
	if (!TheGameLogic->usesWingRoutes() || m_wingRole != WingFlank || !unit)
		return FALSE;
	const auto name = unit->getName();
	if (!strstr(name.str(), "TankGattling") && !strstr(name.str(), "QuadCannon"))
		return FALSE;
	Int count = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->getControllingPlayer() == m_player && !o->isEffectivelyDead() &&
		    o->isKindOf(KINDOF_VEHICLE) && wingAA(o) && ++count >= 26)
			return TRUE;
	return FALSE;
}

// GeneralsX @bugfix ClaudeCode 20/12/2026 Janis: the Superweapon General had 38 Avengers standing in its base, money
// that Humvees, Particle Cannons or Aurora Alphas would have used better; and late in the match Technicals die
// without a kill. Avengers stop at two and one for every three enemy aircraft seen, eight at most.
Bool AIPlayer::spareSentryDrone(const ThingTemplate *unit) const
{
	return unit && TheGameLogic->followsAIRules(AI_RULES_SENTRY_DRONE_DETECTORS) &&
	       strstr(unit->getName().str(), "SentryDrone") && unwantedUnit(unit);
}

Bool AIPlayer::unwantedUnit(const ThingTemplate *unit) const
{
	if (!unit || !TheGameLogic->followsAIRules(AI_RULES_FIELD_FIXES))
		return FALSE;
	const Bool smartRules = TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES);
	const Bool technical = strstr(unit->getName().str(), "Technical") != nullptr;
	const Bool terrorist = strstr(unit->getName().str(), "Terrorist") != nullptr;
	const Bool bus = strstr(unit->getName().str(), "BattleBus") != nullptr;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool microwave = strstr(unit->getName().str(), "TankMicrowave") != nullptr;
	if (TheGameLogic->followsAIRules(AI_RULES_DEFCON_NOTES) && (microwave || strstr(unit->getName().str(), "JetStealthFighter")))
	{
		Int count = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() != m_player || o->isEffectivelyDead()) continue;
			if (o->getTemplate() == unit) ++count;
			if (const auto *production = o->getProductionUpdateInterface())
				count += production->countUnitTypeInQueue(unit);
		}
		return count >= (microwave ? 2 : 4);
	}
	if (TheGameLogic->followsAIRules(AI_RULES_SENTRY_DRONE_DETECTORS) && strstr(unit->getName().str(), "SentryDrone"))
	{
		Bool stealthEnemy = FALSE;
		for (Int i = 0; ThePlayerList && i < ThePlayerList->getPlayerCount() && !stealthEnemy; ++i)
		{
			const Player *p = ThePlayerList->getNthPlayer(i);
			stealthEnemy = p && p != m_player && p->getDefaultTeam() && p->getSide().startsWith("GLA") &&
			               m_player->getRelationship(p->getDefaultTeam()) == ENEMIES;
		}
		Int count = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() != m_player || o->isEffectivelyDead()) continue;
			if (o->getTemplate() == unit) ++count;
			if (const auto *production = o->getProductionUpdateInterface())
				count += production->countUnitTypeInQueue(unit);
		}
		return count >= (stealthEnemy ? 2 : 0);
	}
	if (smartRules && (bus || (now >= 600u * LOGICFRAMES_PER_SECOND && (technical || terrorist))))
	{
		if (!bus && (!m_baseCenterSet || !demolitionTarget(m_baseCenter))) return TRUE;
		Int count = 0, rides = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() != m_player || o->isEffectivelyDead()) continue;
			if (o->getTemplate() == unit) ++count;
			if (strstr(o->getTemplate()->getName().str(), "Technical")) ++rides;
			if (const auto *production = o->getProductionUpdateInterface())
				count += production->countUnitTypeInQueue(unit);
		}
		return count >= (bus ? (m_player->getMoney()->countMoney() >= 6000 ? 3 : 2) : technical ? 1 : 5) ||
		       (terrorist && !rides);
	}
	if (technical && now >= 7 * 60 * LOGICFRAMES_PER_SECOND)
		return TRUE;
	// Only the Avenger: rocket soldiers, Humvees and Quad Cannons also fight ground units and stay wanted.
	if (!strstr(unit->getName().str(), "Avenger"))
		return FALSE;
	Int own = 0, aircraft = 0;
	const Bool smart = TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES);
	Bool airForce = FALSE;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || o->isKindOf(KINDOF_PROJECTILE))
			continue;
		if (o->getControllingPlayer() == m_player)
		{
			own += !o->isKindOf(KINDOF_STRUCTURE) && strstr(o->getTemplate()->getName().str(), "Avenger") != nullptr;
			// GeneralsX @tweak Codex 20/12/2026 Include units already ordered so parallel factories
			// cannot overshoot the support cap. Keep some Avengers to protect the base against jets.
			if (smart && o->isKindOf(KINDOF_STRUCTURE) && o->getProductionUpdateInterface())
				own += o->getProductionUpdateInterface()->countUnitTypeInQueue(unit);
		}
		else if (m_player->getRelationship(o->getTeam()) == ENEMIES && maverickKnowsAbout(o, m_player->getPlayerIndex()))
		{
			if (o->isKindOf(KINDOF_AIRCRAFT) && (!smart || (o->isKindOf(KINDOF_CAN_ATTACK) && !o->isKindOf(KINDOF_HARVESTER))))
				++aircraft;
			if (smart && o->getControllingPlayer()->getSide() == "AmericaAirForceGeneral")
				airForce = TRUE;
		}
	}
	return own >= (smart ? min(6, (airForce ? 3 : 2) + aircraft / 4) : min(8, 2 + aircraft / 3));
}

Bool AIPlayer::preferGattling(const ThingTemplate *unit) const
{
	if (!unit || !TheGameLogic->usesWingFormation() || m_wingRole != WingFlank ||
	    !strstr(unit->getName().str(), "ListeningOutpost"))
		return FALSE;
	// The lane opponent can be GLA even when the other pocket is Air Force.
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (obj->getControllingPlayer() && obj->getControllingPlayer()->getSide() == "AmericaAirForceGeneral" &&
		    m_player->getRelationship(obj->getTeam()) == ENEMIES && !obj->isEffectivelyDead() &&
		    maverickKnowsAbout(obj, m_player->getPlayerIndex()))
			return TRUE;
	return FALSE;
}

Bool AIPlayer::wingGuardAssigned(ObjectID id) const
{
	if (m_wingRole != WingFlank)
		return FALSE;
	for (ObjectID guard : m_wingGuard)
		if (guard == id)
			return TRUE;
	return FALSE;
}

// GeneralsX @feature Codex 17/12/2026 Hostile Dawn team roles.
// Select by the actual starts, not player order. The pocket is the corner
// between two perpendicular flanks. Manual mixed teams keep normal tactics.
void AIPlayer::assignWing()
{
	Player *team[3];
	Coord3D starts[3];
	Int count = 0, enemies = 0;
	m_wingRole = WingNone;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p->isPlayableSide() || !p->isPlayerActive())
			continue;
		if (p != m_player && m_player->getRelationship(p->getDefaultTeam()) != ALLIES)
		{
			++enemies;
			continue;
		}
		if (count == 3 || !maverickStartPositionLoc(p->getMpStartIndex(), &starts[count]))
			return;
		team[count++] = p;
	}
	if (count != 3 || enemies != 3)
		return;
	for (Int i = 0; i < 3; ++i)
	{
		if (team[i]->getSide() != "AmericaAirForceGeneral")
			continue;
		const Coord3D &left = starts[(i + 1) % 3], &right = starts[(i + 2) % 3];
		if (wingDist(starts[i], left) > sqr(1320.0f) || wingDist(starts[i], right) > sqr(1320.0f) ||
		    wingDist(left, right) < sqr(1350.0f))
			continue;
		m_wingPocket = starts[i];
		m_wingRole = team[i] == m_player ? WingPocket : WingFlank;
		// The two clusters of four oil derricks are fixed map landmarks.
		m_wingOil = m_baseCenter.x > m_baseCenter.y ? Coord3D{3020, 340, 0} : Coord3D{300, 3160, 0};
		m_wingOil.z = TheTerrainLogic->getGroundHeight(m_wingOil.x, m_wingOil.y);
		return;
	}
}

// GeneralsX @feature Bluejanis 18/12/2026 On other big team maps the Air Force flies the same Raptor wing
// from its own base, beside its usual ground army.
void AIPlayer::assignRaptorWing()
{
	m_wingRole = WingNone;
	if (m_player->getSide() != "AmericaAirForceGeneral")
		return;
	Int allies = 0, enemies = 0;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p->isPlayableSide() || !p->isPlayerActive())
			continue;
		if (p == m_player || m_player->getRelationship(p->getDefaultTeam()) == ALLIES)
			++allies;
		else
			++enemies;
	}
	if (allies < 3 || enemies < 3)
		return;
	m_wingRole = WingRaptors;
	m_wingPocket = m_baseCenter;
	if (TheGlobalData->m_aiTrace)
	{
		const Coord3D entrance = wingEntrance();
		printf("GX_WING %u %d %.0f %.0f %.0f %.0f %.0f\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(),
		       m_wingPocket.x, m_wingPocket.y, entrance.x, entrance.y, wingNearestEnemy());
	}
}

// GeneralsX @feature ClaudeCode 18/12/2026 Distance to the closest enemy start. Where it is short (Defcon)
// the Air Force cannot leave its ground to the allies and keeps a smaller wing.
Real AIPlayer::wingNearestEnemy() const
{
	Real best = 1.0e9f;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		Coord3D start;
		if (!p->isPlayableSide() || !p->isPlayerActive() || m_player->getRelationship(p->getDefaultTeam()) != ENEMIES ||
		    !maverickStartPositionLoc(p->getMpStartIndex(), &start))
			continue;
		best = min(best, (Real)sqrt(wingDist(m_baseCenter, start)));
	}
	return best;
}

// GeneralsX @feature Bluejanis 18/12/2026 The side of the base that faces the enemy bases, where their
// attacks come in. Without a pocket between two allies the Raptor wing has to cover it itself.
Coord3D AIPlayer::wingEntrance() const
{
	Coord3D sum = {0, 0, 0};
	Int count = 0;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		Coord3D start;
		if (!p->isPlayableSide() || !p->isPlayerActive() || m_player->getRelationship(p->getDefaultTeam()) != ENEMIES ||
		    !maverickStartPositionLoc(p->getMpStartIndex(), &start))
			continue;
		sum.x += start.x;
		sum.y += start.y;
		++count;
	}
	if (!count)
		return m_wingPocket;
	sum.x /= count;
	sum.y /= count;
	return maverickComputeOffsetToward(m_wingPocket, sum, 650.0f);
}

// GeneralsX @feature Bluejanis 18/12/2026 Raids on airfields turned back at the same hidden guns again
// and again: the fog hid them by the next launch. Remember them for a while.
void AIPlayer::rememberGun(const Object *gun, UnsignedInt now)
{
	HiddenGun *slot = &m_hiddenGuns[0];
	for (HiddenGun &memory : m_hiddenGuns)
	{
		if (memory.gun == gun->getID())
		{
			slot = &memory;
			break;
		}
		if (memory.until < slot->until)
			slot = &memory;
	}
	slot->gun = gun->getID();
	slot->pos = *gun->getPosition();
	slot->until = now + 90 * LOGICFRAMES_PER_SECOND;
}

void AIPlayer::wingSupply()
{
	if (hasPlannedSupplyCenter() || m_player->getMoney()->countMoney() < 2200)
		return;
	const ThingTemplate *supplyType = nullptr;
	Int centers = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || !o->isKindOf(KINDOF_FS_SUPPLY_CENTER) || o->isEffectivelyDead())
			continue;
		++centers;
		if (wingFinished(o))
			supplyType = o->getTemplate();
	}
	if (!supplyType || centers >= (isWingPocket() ? 3 : 2))
		return;
	if (m_wingRole == WingFlank)
	{
		// Secure the second local dock before the pocket requests a share.
		Object *second = findSupplyCenter(4500);
		if (second && wingDist(*second->getPosition(), m_baseCenter) < sqr(900.0f) &&
		    isLocationSafe(second->getPosition(), supplyType))
			buildBySupplies(4500, supplyType->getName(), FALSE);
		return;
	}
	// Share only the inner dock of a solvent flank with another income source.
	// Treat human teammate supplies as reserved unless they have spare capacity.
	for (Object *dock = TheGameLogic->getFirstObject(); dock; dock = dock->getNextObject())
	{
		if (!dock->isKindOf(KINDOF_SUPPLY_SOURCE) || !dock->isKindOf(KINDOF_STRUCTURE) || dock->isEffectivelyDead() ||
		    !maverickKnowsAbout(dock, m_player->getPlayerIndex()))
			continue;
		const Coord3D &pos = *dock->getPosition();
		const Real d = wingDist(pos, m_wingPocket);
		if (d < sqr(610.0f) || d > sqr(810.0f) || isCloserToEnemy(&pos))
			continue;
		static const NameKeyType warehouseKey = NAMEKEY("SupplyWarehouseDockUpdate");
		auto warehouse = (SupplyWarehouseDockUpdate *)dock->findUpdateModule(warehouseKey);
		if (!warehouse || warehouse->getBoxesStored() * TheGlobalData->m_baseValuePerSupplyBox < 4500)
			continue;
		Player *partner = nullptr;
		Int collectors = 0;
		Bool taken = FALSE;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->isEffectivelyDead() || wingDist(*obj->getPosition(), pos) > sqr(340.0f))
				continue;
			if (obj->getControllingPlayer() == m_player)
				taken |= obj->isKindOf(KINDOF_FS_SUPPLY_CENTER);
			else if (m_player->getRelationship(obj->getTeam()) == ALLIES)
			{
				if (obj->isKindOf(KINDOF_FS_SUPPLY_CENTER) && wingFinished(obj))
					partner = obj->getControllingPlayer();
				if (obj->isKindOf(KINDOF_HARVESTER))
					++collectors;
			}
		}
		if (taken || !partner || partner->getMoney()->countMoney() < 1200 ||
		    partner->countObjects(MAKE_KINDOF_MASK(KINDOF_FS_SUPPLY_CENTER), KINDOFMASK_NONE) < 2 ||
		    collectors > (partner->getSide().startsWith("GLA") ? 5 : 2))
			continue;
		Coord3D site = maverickComputeOffsetToward(pos, m_wingPocket, 175.0f);
		if (m_player->canBuild(supplyType) && isLocationSafe(&site, supplyType))
		{
			buildSpecificBuildingNearPosition(supplyType->getName(), &site);
			return;
		}
	}
}

void AIPlayer::wingFlank()
{
	const Bool line = TheGameLogic->usesWingFormation();
	const Bool support = TheGameLogic->usesWingSupport();
	const UnsignedInt now = TheGameLogic->getFrame();
	Object *threat = nullptr;
	Real closest = sqr(support ? 1080.0f : 680.0f);
	const Bool tactics = TheGameLogic->usesWingTactics();
	Object *intruder = nullptr, *strike = nullptr;
	Coord3D posts[2] = {m_wingOil, m_wingOil};
	Bool held[2] = {};
	Real closestIntruder = sqr(510.0f);
	const Bool smart = TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES);
	Object *units[64];
	Int count = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (tactics && !o->isEffectivelyDead() && !o->isContained())
		{
			const auto relation = m_player->getRelationship(o->getTeam());
			const Real d = wingDist(*o->getPosition(), m_wingOil);
			if (relation == ALLIES || o->getControllingPlayer() == m_player)
			{
				if (d < sqr(480.0f) && o->getTemplate()->getName() == "TechOilDerrick")
				{
					const Int end = o->getPosition()->y > m_wingOil.y ? 1 : 0;
					held[end] = TRUE;
					posts[end] = maverickComputeOffsetToward(*o->getPosition(), m_wingOil, 65.0f);
				}
				if (o->isKindOf(KINDOF_AIRCRAFT) && o->getAI())
				{
					Object *target = o->getAI()->getCurrentVictim();
					if (target && !target->isEffectivelyDead() && wingAA(target) &&
					    m_player->getRelationship(target->getTeam()) == ENEMIES &&
					    wingDist(*target->getPosition(), m_wingOil) < sqr(680.0f) &&
					    maverickKnowsAbout(target, m_player->getPlayerIndex()) && !TheGameLogic->isNoRushProtected(target, m_player))
						strike = target;
				}
			}
			else if (relation == ENEMIES && d < closestIntruder && o->isKindOf(KINDOF_INFANTRY) &&
			         (smart || o->hasSpecialPower(SPECIAL_INFANTRY_CAPTURE_BUILDING) || o->hasSpecialPower(SPECIAL_BLACKLOTUS_CAPTURE_BUILDING)) &&
			         maverickKnowsAbout(o, m_player->getPlayerIndex()) && !TheGameLogic->isNoRushProtected(o, m_player))
			{
				closestIntruder = d;
				intruder = o;
			}
		}
		if (o->isEffectivelyDead() || o->isContained() || !o->isKindOf(KINDOF_CAN_ATTACK) ||
		    o->isKindOf(KINDOF_STRUCTURE) || o->isKindOf(KINDOF_PROJECTILE))
			continue;
		if (o->getControllingPlayer() == m_player && o->getAI() && !o->isKindOf(KINDOF_AIRCRAFT) &&
		    !o->isKindOf(KINDOF_DOZER) && !o->isKindOf(KINDOF_HARVESTER) && !isRadarVan(o->getTemplate()) &&
		    (wingAA(o) || (!line && (!support || !m_player->getSide().startsWith("GLA")) && maverickTemplateCanAttackAir(o->getTemplate()))) && count < 64)
			units[count++] = o;
		else if (m_player->getRelationship(o->getTeam()) == ENEMIES &&
		         wingDist(*o->getPosition(), m_wingPocket) < closest &&
		         maverickKnowsAbout(o, m_player->getPlayerIndex()) && !TheGameLogic->isNoRushProtected(o, m_player))
		{
			threat = o;
			closest = wingDist(*o->getPosition(), m_wingPocket);
		}
	}
	const Bool early = TheGameLogic->isNoRushEconomyPhase() && !preparingArmy();
	if (now % (6 * LOGICFRAMES_PER_SECOND) == 0 && !threat)
		wingSupply();
	const Int goal = support && !early ? (threat ? 20 : 16) : threat ? 12 : (early ? (isRushAI() ? 4 : 3) : (isRushAI() ? 14 : 10));
	if (count < goal && m_player->getMoney()->countMoney() > (early ? 2250u : 900u))
	{
		const auto side = m_player->getSide();
		if (side.startsWith("GLA"))
			queueRushUnit("VehicleQuadCannon");
		if (side.startsWith("China"))
			queueRushUnit("TankGattling");
	}
	if (!count)
	{
		for (auto &id : m_wingGuard)
			id = INVALID_ID;
		return;
	}
	// Keep most mobile AA between the contested derricks and the enemy.
	// Each flank contributes just one vehicle to the pocket entrance.
	Int need = line ? (TheGameLogic->usesWingRoutes() ? min(wingPosts, count) : min(12, count - count / 5)) :
	    min(count, (support || threat) ? 4 : (isRushAI() ? 3 : 2));
	// GeneralsX @feature Codex 21/12/2026 Keep a small oil screen, release surplus AA for a push.
	if (smart && !early && !threat && !intruder && !strike)
	{
		Real ours, theirs;
		localGroundPower(m_player, m_wingOil, 750.0f, &ours, &theirs);
		if (ours > max(2500.0f, 2.0f * theirs))
			need = min(need, 4);
	}
	const Coord3D screen = maverickComputeOffsetToward(m_wingPocket, m_baseCenter, 395.0f);
	for (Int i = 0; i < need; ++i)
	{
		// Leave a pair on pocket duty. The lane pair splits across the two
		// oil clusters, intercepts capturers and helps finish allied air strikes.
		const Int end = i / 2;
		Object *priority = threat;
		if (!priority && tactics && !(i % 2))
			priority = intruder && (held[0] || held[1]) ? intruder : strike;
		Coord3D goalPos;
		if (line)
		{
			const Bool entrance = i == 1;
			const Bool east = m_wingOil.x > m_wingOil.y;
			// The lower-coordinate pocket approaches the east oil from the left.
			// Its opponents come down from y=3000. Transpose for the other lane.
			const Bool north = TheGameLogic->usesWingRoutes() ? m_wingPocket.y < 1750.0f : m_wingPocket.y > 1750.0f;
			const Int rank = i > 1 ? i - 1 : 0;
			// Mirror the two approaches. Stagger adjacent vehicles to overlap
			// their firing arcs without concentrating the whole line on one point.
			const Real along = (rank % 6) * 118.0f + (rank >= 6 ? 59.0f : 0.0f);
			const Real depth = 760.0f + (rank % 2) * 72.0f + (rank >= 6 ? 195.0f : 0.0f);
			const Real x = north ? 2470.0f + along : 3500.0f - depth;
			const Real y = north ? depth : 1030.0f - along;
			goalPos = east ? Coord3D{x, y, 0} : Coord3D{y, x, 0};
			if (rank >= 11)
			{
				// Reinforce the oil line in waves, then push up the lane with surplus AA.
				const Real advance = 130.0f + 110.0f * ((rank - 11) / 6);
				if (north)
				{
					goalPos = east ? Coord3D{x, y + advance, 0} : Coord3D{y + advance, x, 0};
				}
				else
					goalPos = east ? Coord3D{x - advance, y, 0} : Coord3D{y, x - advance, 0};
			}
			if (entrance)
			{
				goalPos = maverickComputeOffsetToward(m_wingPocket, Coord3D{1750,1750,0}, 610.0f);
				goalPos.x += east ? 54.0f : -54.0f;
				goalPos.y += east ? -54.0f : 54.0f;
			}
			goalPos.z = TheTerrainLogic->getGroundHeight(goalPos.x, goalPos.y);
			priority = entrance ? threat : ((smart || rank < 2) && intruder ? intruder : strike);
			if (priority && wingDist(goalPos, *priority->getPosition()) > sqr(entrance ? 400.0f : (smart && priority == intruder ? 650.0f : 345.0f)))
				priority = nullptr;
		}
		else
			goalPos = priority ? *priority->getPosition() : (support && i % 2 ? screen : posts[end]);
		Int best = i;
		for (Int j = i; j < count; ++j)
			if (units[j]->getID() == m_wingGuard[i] ||
			    (units[best]->getID() != m_wingGuard[i] &&
			     wingDist(*units[j]->getPosition(), goalPos) < wingDist(*units[best]->getPosition(), goalPos)))
				best = j;
		Object *unit = units[best];
		units[best] = units[i];
		units[i] = unit;
		const Bool fresh = m_wingGuard[i] != unit->getID();
		m_wingGuard[i] = unit->getID();
		auto ai = unit->getAI();
		if (priority && ai->getCurrentVictim() != priority &&
		    unit->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, priority, CMD_FROM_AI) >=
		        ATTACKRESULT_POSSIBLE_AFTER_MOVING)
		{
			if (TheGlobalData->m_aiTrace && !threat)
				printf("GX_COVER %u %d %d %d %s\n", now, m_player->getPlayerIndex(), int(unit->getID()), int(priority->getID()), priority == intruder ? "capture" : "strike");
			ai->aiAttackObject(priority, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
		else if (line && !priority)
		{
			const Real gap = wingDist(*unit->getPosition(), goalPos);
			if (TheGameLogic->usesWingRoutes() && gap > sqr(425.0f) && (fresh || ai->isIdle() || now % (8 * LOGICFRAMES_PER_SECOND) == 0))
				ai->aiAttackMoveToPosition(&goalPos, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			else if (fresh || (gap > sqr(135.0f) && (!ai->isAttacking() || gap > sqr(365.0f))) || ai->isIdle())
				ai->aiGuardPosition(&goalPos, GUARDMODE_NORMAL, CMD_FROM_AI);
		}
		else if (!line && !priority && (!ai->isAttacking() || (support && i % 2 &&
		         wingDist(*unit->getPosition(), goalPos) > sqr(530.0f))) &&
		         (fresh || ai->isIdle() ||
		          (now % (6 * LOGICFRAMES_PER_SECOND) == 0 && wingDist(*unit->getPosition(), goalPos) > sqr(390.0f))))
			ai->aiGuardPosition(&goalPos, GUARDMODE_NORMAL, CMD_FROM_AI);
	}
	for (Int i = need; i < wingPosts; ++i)
		m_wingGuard[i] = INVALID_ID;
	m_strategy = threat ? "Covering Air Force" : "Holding oils";
}

// Deny a held derrick only when a visible superior ground force blocks recapture.
Bool MaverickAI::wingOilBlocked(Player *player, Object *oil)
{
	Int balance = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || o->isContained() || o->isKindOf(KINDOF_AIRCRAFT) ||
		    !o->isKindOf(KINDOF_CAN_ATTACK) || wingDist(*o->getPosition(), *oil->getPosition()) > sqr(420.0f))
			continue;
		if (o->getControllingPlayer() == player || player->getRelationship(o->getTeam()) == ALLIES)
		{
			if (o->findSpecialPowerModuleInterface(SPECIAL_INFANTRY_CAPTURE_BUILDING))
				return FALSE;
			--balance;
		}
		else if (player->getRelationship(o->getTeam()) == ENEMIES && maverickKnowsAbout(o, player->getPlayerIndex()))
			++balance;
	}
	return balance >= 2;
}

// Use the same route test at assignment and on approach. Allow for the
// turning arc beyond the aim point before the aircraft can return home.
Bool MaverickAI::wingRouteUnsafe(const Coord3D &from, const Coord3D &to, const Coord3D &gun, Bool routes)
{
	const Real dx = to.x - from.x, dy = to.y - from.y;
	const Real range = max(1.0f, WWMath::Sqrtf(dx * dx + dy * dy));
	const Real along = ((gun.x - from.x) * dx + (gun.y - from.y) * dy) / range;
	const Real ratio = max(0.0f, min(range + (routes ? 85.0f : 150.0f), along)) / range;
	Coord3D nearest = from;
	nearest.x += ratio * dx;
	nearest.y += ratio * dy;
	return wingDist(nearest, gun) < sqr(routes ? 245.0f : 365.0f);
}

// GeneralsX @feature Bluejanis 18/12/2026 The player (or an ally) sees the whole leg right now, so no
// gun can hide in the fog along it.
Bool MaverickAI::wingLegSeen(Int playerIndex, const Coord3D &from, const Coord3D &to)
{
	const Real dx = to.x - from.x, dy = to.y - from.y;
	const Int steps = max(1, Int(WWMath::Sqrtf(dx * dx + dy * dy) / 150.0f));
	for (Int i = 0; i <= steps; ++i)
	{
		const Coord3D point = {from.x + dx * i / steps, from.y + dy * i / steps, 0};
		if (ThePartitionManager->getShroudStatusForPlayer(playerIndex, &point) != CELLSHROUD_CLEAR)
			return FALSE;
	}
	return TRUE;
}

Bool AIPlayer::waitsForVolley(ObjectID jet) const
{
	for (Int i = 0; i < m_volleySize; ++i)
		if (m_volley[i].launch && (m_volley[i].jet[0] == jet || m_volley[i].jet[1] == jet))
			return TRUE;
	return FALSE;
}

Bool AIPlayer::isVolleyTarget(ObjectID target) const
{
	for (Int i = 0; i < m_volleySize; ++i)
		if (m_volley[i].target == target)
			return TRUE;
	return FALSE;
}

void AIPlayer::launchDueRaptorPairs()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for (Int i = 0; i < m_volleySize; ++i)
	{
		RaptorPair &pair = m_volley[i];
		if (!pair.launch || now < pair.launch)
			continue;
		pair.launch = 0;
		Object *target = TheGameLogic->findObjectByID(pair.target);
		if (!target || target->isEffectivelyDead() || m_player->getRelationship(target->getTeam()) != ENEMIES)
			continue;
		for (ObjectID id : pair.jet)
		{
			Object *jet = TheGameLogic->findObjectByID(id);
			if (wingFinished(jet) && jet->getControllingPlayer() == m_player && jet->getAI())
				jet->getAI()->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
	}
	if (m_volleySize && now >= m_volleyEnd)
		m_volleySize = 0;
}

// Pairs strike separate air defenses at the same moment, so no gun survives to cover another.
Bool AIPlayer::planRaptorVolley(Object **flight, Int ready, Object **aa, Int guns, const ObjectID *missions, Int missionCount)
{
	constexpr Real raptorSpeed = 175.0f;
	constexpr Int fullGunList = 64;
	if (m_volleySize || guns >= fullGunList)
		return FALSE;
	const Coord3D rally = wingRallyPoint();
	Object *jets[32];
	Int assembled = 0;
	for (Int i = 0; i < ready; ++i)
		if (flight[i]->isAirborneTarget() && wingDist(*flight[i]->getPosition(), rally) <= sqr(155.0f))
			jets[assembled++] = flight[i];
	if (assembled < 4)
		return FALSE;

	Object *targets[fullGunList];
	Int count = 0;
	const Bool massed = TheGameLogic->followsAIRules(AI_RULES_MASSED_WING);
	for (Int i = 0; i < guns; ++i)
	{
		Object *gun = aa[i];
		Bool inbound = FALSE;
		for (Int j = 0; j < missionCount; ++j)
			inbound |= missions[j] == gun->getID();
		const Bool post = massed && gun->isKindOf(KINDOF_STRUCTURE);
		if (inbound || (!gun->isKindOf(KINDOF_VEHICLE) && !post) || gun->isContained() || TheGameLogic->isNoRushProtected(gun, m_player) ||
		    jets[0]->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, gun, CMD_FROM_AI) < ATTACKRESULT_POSSIBLE_AFTER_MOVING)
			continue;
		// A Gattling Cannon or Stinger Site outlasts one pair: give it two.
		for (Int copy = 0; copy < (post ? 2 : 1) && count < fullGunList; ++copy)
		{
			Int at = count++;
			const Real distance = wingDist(*gun->getPosition(), rally);
			for (; at > 0 && wingDist(*targets[at - 1]->getPosition(), rally) > distance; --at)
				targets[at] = targets[at - 1];
			targets[at] = gun;
		}
	}
	if (count > maxRaptorPairs)
		count = maxRaptorPairs;

	auto removeTarget = [&](Int index) {
		for (Int i = index + 1; i < count; ++i)
			targets[i - 1] = targets[i];
		--count;
	};
	auto unsafe = [&](const Object *target) {
		for (Int g = 0; g < guns; ++g)
		{
			Bool struck = FALSE;
			for (Int k = 0; k < count; ++k)
				struck |= aa[g] == targets[k];
			// A separate target being attacked is still dangerous until its gun is destroyed.
			if (TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES) && aa[g] != target && !(massed && struck) &&
			    wingDist(*target->getPosition(), *aa[g]->getPosition()) < sqr(430.0f)) return TRUE;
			if (!struck && wingRouteUnsafe(rally, *target->getPosition(), *aa[g]->getPosition(), raptorWing() || TheGameLogic->usesWingRoutes()))
				return TRUE;
		}
		return FALSE;
	};
	for (Bool changed = TRUE; changed && count >= 2;)
	{
		changed = FALSE;
		for (Int i = 0; i < count && !changed; ++i)
		{
			if (unsafe(targets[i]))
			{
				removeTarget(i);
				changed = TRUE;
			}
		}
		if (!changed && count > assembled / 2)
		{
			removeTarget(count - 1);
			changed = TRUE;
		}
	}
	if (count < 2)
		return FALSE;

	Real distance[maxRaptorPairs];
	Real longest = 0;
	for (Int t = 0; t < count; ++t)
	{
		RaptorPair &pair = m_volley[t];
		pair.target = targets[t]->getID();
		distance[t] = 0;
		for (Int k = 0; k < 2; ++k)
		{
			Int pick = t * 2 + k;
			for (Int j = pick + 1; j < assembled; ++j)
				if (wingDist(*jets[j]->getPosition(), *targets[t]->getPosition()) <
				    wingDist(*jets[pick]->getPosition(), *targets[t]->getPosition()))
					pick = j;
			Object *jet = jets[pick];
			jets[pick] = jets[t * 2 + k];
			jets[t * 2 + k] = jet;
			pair.jet[k] = jet->getID();
			distance[t] = max(distance[t], WWMath::Sqrtf(wingDist(*jet->getPosition(), *targets[t]->getPosition())));
		}
		longest = max(longest, distance[t]);
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	for (Int t = 0; t < count; ++t)
		m_volley[t].launch = now + UnsignedInt((longest - distance[t]) / raptorSpeed * LOGICFRAMES_PER_SECOND);
	m_volleySize = count;
	m_volleyEnd = now + UnsignedInt((longest / raptorSpeed + 6.0f) * LOGICFRAMES_PER_SECOND);
	if (TheGlobalData->m_aiTrace)
		printf("GX_VOLLEY %u %d %d\n", now, m_player->getPlayerIndex(), count);
	launchDueRaptorPairs();
	m_wingNext = now + 2 * LOGICFRAMES_PER_SECOND;
	m_strategy = "Raptor volley";
	return TRUE;
}

// Scan a hidden tunnel entrance and send the flight back at it once it shows.
// GeneralsX @feature Codex 21/12/2026 Schedule the escort missile impacts relative to actual ejection.
void AIPlayer::noteBunkerBusterImpact(ObjectID target, ObjectID launcher)
{
	if (TheGameLogic->followsAIRules(AI_RULES_FORWARD_STAGING))
	{
		// Impacts can follow the release of both escorts. Report the actual
		// ejection independently of whether the wing has begun its next sortie.
		if (TheGlobalData->m_aiTrace)
			printf("GX_BUSTER_IMPACT %u %d %d %d\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), int(target), int(launcher));
		if (m_wingTunnel == target && !m_wingImpact && (launcher == INVALID_ID || launcher == m_wingBomber))
			m_wingImpact = TheGameLogic->getFrame() + 2 * LOGICFRAMES_PER_SECOND;
		return;
	}
	if (m_wingTunnel != target || m_wingImpact != 0 || (launcher != INVALID_ID && launcher != m_wingBomber)) return;
	m_wingImpact = TheGameLogic->getFrame() + 2 * LOGICFRAMES_PER_SECOND;
	if (TheGlobalData->m_aiTrace)
		printf("GX_BUSTER_IMPACT %u %d %d %d\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), int(target), int(launcher));
}

// GeneralsX @feature Codex 21/12/2026 A building hit is not a successful
// Buster combination if the expelled units survive untouched. One nearby
// armed escort can target visible survivors directly rather than trusting splash.
void AIPlayer::followBunkerBusterSurvivors(ObjectID target, ObjectID launcher, const ObjectID *survivors, Int count)
{
	if (!TheGameLogic->followsAIRules(AI_RULES_BUSTER_RECOVERY) || (!raptorWing() && !isWingPocket())) return;
	const auto now = TheGameLogic->getFrame();
	const Bool reserved = (TheGameLogic->followsAIRules(AI_RULES_BUSTER_RESERVE) && !TheGameLogic->followsAIRules(AI_RULES_FAST_RAID_CREWS)) && now < m_busterReserveUntil &&
	    m_busterReserveTarget == target && m_busterReserveLead == launcher;
	const ObjectID reserveJet = reserved ? m_busterReserveJet : INVALID_ID;
	if (reserved) m_busterReserveUntil = 0; // Empty/all killed/unsafe also release it.
	if (count == 0) return;
	Object *entrance = TheGameLogic->findObjectByID(target);
	if (!entrance || !maverickKnowsAbout(entrance, m_player->getPlayerIndex())) return;
	const Int me = m_player->getPlayerIndex();
	Object *bestJet = nullptr, *bestTarget = nullptr;
	Real bestCost = 1.0e9f;
	std::vector<Object *> guns;
	for (Object *gun = TheGameLogic->getFirstObject(); gun; gun = gun->getNextObject())
		if (wingFinished(gun) && m_player->getRelationship(gun->getTeam()) == ENEMIES &&
		    !gun->isKindOf(KINDOF_AIRCRAFT) && maverickKnowsAbout(gun, me) && maverickTemplateCanAttackAir(gun->getTemplate()) &&
		    !(m_player->getSide() == "AmericaAirForceGeneral" && maverickTemplateMissileAA(gun->getTemplate())))
			guns.push_back(gun);
	for (Object *jet = TheGameLogic->getFirstObject(); jet; jet = jet->getNextObject())
	{
		if (jet->getControllingPlayer() != m_player || !wingFinished(jet) || !jet->isAirborneTarget() || !jet->getAI() ||
		    !strstr(jet->getTemplate()->getName().str(), "JetRaptor") || jet->getID() == m_wingGuard[0] || jet->getID() == m_wingGuard[1] ||
		    waitsForVolley(jet->getID()) || (m_routeTarget != INVALID_ID && (jet->getID() == m_routeJet[0] || jet->getID() == m_routeJet[1]))) continue;
		const Weapon *weapon = jet->getCurrentWeapon();
		if (!weapon || weapon->getRemainingAmmo() == 0 || weapon->getRemainingAmmo() < static_cast<UnsignedInt>(weapon->getClipSize())) continue;
		const auto *body = jet->getBodyModule();
		if (!body || body->getHealth() < 0.30f * body->getMaxHealth()) continue;
		const Object *victim = jet->getAI()->getCurrentVictim();
		const Bool reserve = jet->getID() == reserveJet;
		const Bool paired = reserve || victim == entrance || jet->getAI()->getGoalObject() == entrance;
		if (!paired && (jet->getAI()->isAttacking() || victim || jet->getAI()->getGoalObject() || wingDist(*jet->getPosition(), *entrance->getPosition()) > sqr(800.0f))) continue;
		for (Int i = 0; i < count; ++i)
		{
			Object *unit = TheGameLogic->findObjectByID(survivors[i]);
			if (!wingFinished(unit) || unit->isContained() || unit->isAirborneTarget() || m_player->getRelationship(unit->getTeam()) != ENEMIES ||
			    !maverickKnowsAbout(unit, me) || TheGameLogic->isNoRushProtected(unit, m_player) ||
			    jet->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, unit, CMD_FROM_AI) < ATTACKRESULT_POSSIBLE_AFTER_MOVING) continue;
			Bool safe = TRUE;
			for (Object *gun : guns)
				if (wingRouteUnsafe(*jet->getPosition(), *unit->getPosition(), *gun->getPosition(), TRUE)) { safe = FALSE; break; }
			if (!safe) continue;
			const Real cost = wingDist(*jet->getPosition(), *unit->getPosition()) + (paired ? 0.0f : sqr(300.0f)) - (reserve ? sqr(500.0f) : 0.0f);
			if (cost < bestCost) { bestCost = cost; bestJet = jet; bestTarget = unit; }
		}
	}
	if (bestJet)
	{
		bestJet->getAI()->aiAttackObject(bestTarget, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		if (TheGlobalData->m_aiTrace)
			printf("GX_BUSTER_RETARGET %u %d %d %d %d %d\n", now, me, int(target), int(launcher), int(bestJet->getID()), int(bestTarget->getID()));
	}
	else if (TheGlobalData->m_aiTrace)
		printf("GX_BUSTER_NO_RECOVERY %u %d %d %d %d\n", now, me, int(target), int(launcher), count);
}

// GeneralsX @feature Codex 21/12/2026 Assemble the bomber and both escorts over the
// same safe friendly rally point. Release the escorts two seconds after the lead,
// rather than waiting for the bomb to land before they begin their approach.
Coord3D AIPlayer::wingRallyPoint() const
{
	return TheGameLogic->followsAIRules(AI_RULES_FORWARD_STAGING) &&
	    TheGameLogic->getFrame() < m_wingRallyUntil ? m_wingRally : m_wingPocket;
}

Coord3D AIPlayer::chooseWingRally(const Coord3D &target, Object **aa, Int guns, Bool routes) const
{
	const Coord3D initial = wingRallyPoint();
	Coord3D best = initial;
	if (guns >= 64) return best;
	const Bool stagger = TheGameLogic->followsAIRules(AI_RULES_FAST_RAID_CREWS);
	const Real minStage = stagger ? 850.0f : 500.0f;
	Coord3D fallback = initial;
	Real fallbackDistance = wingDist(initial,target);
	if (stagger && fallbackDistance < sqr(650.0f)) fallbackDistance = 1.0e9f;
	Real bestDistance = wingDist(best, target);
	if (stagger && bestDistance < sqr(minStage))
		bestDistance = 1.0e9f; // Prefer a sufficiently distant friendly site even if it is farther away.

	// Prefer a friendly forward structure (including an ally's base or tunnel)
	// over waiting at home. Keep clear of enemy guns and contested ground.
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (!wingFinished(o) || !o->isKindOf(KINDOF_STRUCTURE) ||
		    (o->getControllingPlayer() != m_player && m_player->getRelationship(o->getTeam()) != ALLIES))
			continue;
		const Coord3D pos = *o->getPosition();
		const Real d = wingDist(pos, target);
		const Bool preferred = d >= sqr(minStage) && WWMath::Sqrtf(d) + 300.0f < WWMath::Sqrtf(bestDistance);
		const Bool closeFallback = stagger && d >= sqr(650.0f) && d < sqr(minStage) && d < fallbackDistance;
		if (!preferred && !closeFallback) continue;
		Real friendly, enemy;
		localGroundPower(m_player, pos, 500.0f, &friendly, &enemy);
		if (enemy > 0.0f && enemy >= friendly) continue;
		Bool safe = TRUE;
		for (Int j = 0; j < guns; ++j)
		{
			const Coord3D &gun = *aa[j]->getPosition();
			if (wingDist(pos, gun) < sqr(480.0f) ||
			    wingRouteUnsafe(initial, pos, gun, routes) ||
			    wingRouteUnsafe(pos, target, gun, routes))
				{ safe = FALSE; break; }
		}
		if (!safe) continue;
		if (preferred) { best = pos; bestDistance = d; }
		else if (closeFallback) { fallback = pos; fallbackDistance = d; }
	}
	return stagger && bestDistance >= 1.0e9f && fallbackDistance < 1.0e9f ? fallback : best;
}

Bool AIPlayer::followStagedTunnelStrike()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_FORWARD_STAGING) || m_wingTunnel == INVALID_ID)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame(), second = LOGICFRAMES_PER_SECOND;
	const Bool refined = TheGameLogic->followsAIRules(AI_RULES_REFINED_STAGING);
	const UnsignedInt releaseDelay = refined ? 13 * second / 10 : 2 * second;
	const Bool stagger = TheGameLogic->followsAIRules(AI_RULES_FAST_RAID_CREWS);
	// Controlled trials: two simultaneous Raptor salvos can destroy a
	// populated tunnel before the penetrating missile ejects its crew.
	// Keep the 1.3 s lead escort, but release the second at 2.4 s.
	const UnsignedInt lateDelay = stagger ? 24 * second / 10 : releaseDelay;
	Object *target = TheGameLogic->findObjectByID(m_wingTunnel);
	Object *lead = TheGameLogic->findObjectByID(m_wingBomber);
	Object *escorts[2] = { TheGameLogic->findObjectByID(m_wingGuard[0]), TheGameLogic->findObjectByID(m_wingGuard[1]) };
	auto armed = [&](Object *jet) {
		return wingFinished(jet) && jet->getControllingPlayer() == m_player && jet->getAI() &&
		       jet->getCurrentWeapon() && jet->getCurrentWeapon()->getRemainingAmmo() > 0;
	};
	auto cancel = [&](const char *reason) {
		if (TheGlobalData->m_aiTrace)
			printf("GX_BUSTER_ABORT %u %d %d %s\n", now, m_player->getPlayerIndex(), int(m_wingTunnel), reason);
		m_wingTunnel = INVALID_ID;
		if ((TheGameLogic->followsAIRules(AI_RULES_BUSTER_RESERVE) && !TheGameLogic->followsAIRules(AI_RULES_FAST_RAID_CREWS)) && m_busterReserveTarget == (target ? target->getID() : INVALID_ID))
			m_busterReserveUntil = 0;
		m_wingGuard[0] = m_wingGuard[1] = INVALID_ID;
		m_wingBomber = INVALID_ID;
		m_wingRallyUntil = 0;
		m_busterLaunch = 0;
		m_wingImpact = 0;
		m_wingNext = now + second;
	};
	if (!target || target->isEffectivelyDead() || m_player->getRelationship(target->getTeam()) != ENEMIES)
		{ cancel("target-lost"); return TRUE; }
	if (TheGameLogic->isNoRushProtected(target, m_player))
		{ cancel("no-rush"); return TRUE; }
	if (now >= m_wingNext)
		{ cancel("assembly-timeout"); return TRUE; }

	if (!m_busterLaunch)
	{
		if (stagger && wingDist(m_busterStage, *target->getPosition()) < sqr(650.0f))
			{ cancel("stage-too-close"); return TRUE; }
		if (!armed(lead) || !armed(escorts[0]) || !armed(escorts[1]))
			{ cancel("aircraft-unavailable"); return TRUE; }
		Object *group[] = {lead, escorts[0], escorts[1]};
		Bool assembled = TRUE;
		for (Int i = 0; i < 3; ++i)
		{
			Object *jet = group[i];
			assembled &= jet->isAirborneTarget() && wingDist(*jet->getPosition(), m_busterStage) <= sqr(220.0f) &&
			    wingDist(*jet->getPosition(), *lead->getPosition()) <= sqr(155.0f);
			// Similar approach distances reduce the spread of weapon arrival times.
			if (stagger)
			{
				// Wide staging consistently damaged every ejected unit. Stay
				// outside the near-target window even during the holding circle.
				const Real minRelease = wingDist(m_busterStage, *target->getPosition()) >= sqr(850.0f) ? 700.0f : 400.0f;
				assembled &= wingDist(*jet->getPosition(), *target->getPosition()) >= sqr(minRelease);
			}
			if (refined)
				assembled &= fabs(WWMath::Sqrtf(wingDist(*jet->getPosition(), *target->getPosition())) -
				    WWMath::Sqrtf(wingDist(*lead->getPosition(), *target->getPosition()))) <= 100.0f;
			if (now % second == 0 && (jet->getAI()->isIdle() ||
			    wingDist(*jet->getPosition(), m_busterStage) > sqr(240.0f)))
			{
				Coord3D hold = m_busterStage;
				hold.x += (now / (3 * second)) % 2 ? 80.0f : -80.0f;
				hold.y += Real(i - 1) * 25.0f;
				jet->getAI()->aiMoveToPosition(&hold, CMD_FROM_AI);
			}
		}
		if (!assembled) return TRUE;
		if (!maverickKnowsAbout(target, m_player->getPlayerIndex()))
		{
			if (m_wingScanTarget != target->getID() || now >= m_wingScanUntil)
			{
				m_wingScanPos = *target->getPosition();
				m_wingScanTarget = target->getID();
				m_wingScanUntil = now + 12 * second;
			}
			return TRUE;
		}
		// Recheck known hard AA along the departure route; a newly arrived gun
		// must not turn the staging airspace into a trap.
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o != target && wingFinished(o) && !o->isKindOf(KINDOF_AIRCRAFT) &&
			    m_player->getRelationship(o->getTeam()) == ENEMIES &&
			    maverickKnowsAbout(o, m_player->getPlayerIndex()) &&
			    maverickTemplateCanAttackAir(o->getTemplate()) &&
			    !(m_player->getSide() == "AmericaAirForceGeneral" && maverickTemplateMissileAA(o->getTemplate())) &&
			    wingRouteUnsafe(m_busterStage, *target->getPosition(), *o->getPosition(), TRUE))
				{ cancel("new-aa"); return TRUE; }
		if (lead->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, target, CMD_FROM_AI) < ATTACKRESULT_POSSIBLE_AFTER_MOVING)
			{ cancel("lead-cannot-attack"); return TRUE; }
		m_busterLaunch = now;
		m_wingNext = now + 35 * second;
		lead->getAI()->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		if (target->getControllingPlayer()->getSide() == "GLAStealthGeneral" || target->testStatus(OBJECT_STATUS_STEALTHED))
		{
			m_wingScanPos = *target->getPosition();
			m_wingScanTarget = target->getID();
			m_wingScanUntil = now + 18 * second;
		}
		if (TheGlobalData->m_aiTrace)
			printf("GX_BUSTER_LEAD %u %d %d %d %.0f %.0f %.0f\n", now, m_player->getPlayerIndex(), int(lead->getID()),
			       int(target->getID()), m_busterStage.x, m_busterStage.y,
			       WWMath::Sqrtf(wingDist(*lead->getPosition(), *target->getPosition())));
		return TRUE;
	}
	if (now < m_busterLaunch + releaseDelay) return TRUE;
	if ((TheGameLogic->followsAIRules(AI_RULES_BUSTER_RESERVE) && !TheGameLogic->followsAIRules(AI_RULES_FAST_RAID_CREWS)) && now < m_busterReserveUntil && m_busterReserveTarget == target->getID() && m_busterReserveLead == m_wingBomber)
	{
		if (Object *jet = TheGameLogic->findObjectByID(m_busterReserveJet))
			if (armed(jet))
			{
				// Follow the strike from outside the tunnel's firing radius.
				Coord3D hold = maverickComputeOffsetToward(*target->getPosition(), m_busterStage, 550.0f);
				jet->getAI()->aiMoveToPosition(&hold, CMD_FROM_AI);
				m_busterReserveUntil = now + 25 * second;
			}
	}
	for (Int i = 0; i < 2; ++i)
	{
		if (m_wingGuard[i] == INVALID_ID) continue;
		const UnsignedInt delay = i == 1 ? lateDelay : releaseDelay;
		if (now < m_busterLaunch + delay) continue;
		Object *jet = escorts[i];
		if (armed(jet) && (wingFinished(lead) || m_wingImpact) &&
		    maverickKnowsAbout(target, m_player->getPlayerIndex()) &&
		    jet->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, target, CMD_FROM_AI) >= ATTACKRESULT_POSSIBLE_AFTER_MOVING)
		{
			jet->getAI()->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_BUSTER_FOLLOW %u %d %d %d %u\n", now, m_player->getPlayerIndex(),
				       int(jet->getID()), int(target->getID()), m_busterLaunch + delay);
		}
		m_wingGuard[i] = INVALID_ID;
	}
	if (stagger && (m_wingGuard[0] != INVALID_ID || m_wingGuard[1] != INVALID_ID)) return TRUE;
	// All release orders have been handled. Do not block the entire wing
	// waiting for an ejection that might never occur (empty/destroyed tunnel).
	if (TheGlobalData->m_aiTrace)
		printf("GX_BUSTER_RELEASED %u %d %d\n", now, m_player->getPlayerIndex(), int(m_wingTunnel));
	m_wingTunnel = INVALID_ID;
	m_busterLaunch = 0;
	m_wingNext = now + second;
	return TRUE;
}

void AIPlayer::followTunnelStrike()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	// The scan lasts about 13 seconds. Start late enough to cover an
	// incoming flight, or immediately if a recently observed entrance hides.
	if (m_wingScanTarget != INVALID_ID && now < m_wingScanUntil)
	{
		Object *entrance = TheGameLogic->findObjectByID(m_wingScanTarget);
		Object *lead = TheGameLogic->findObjectByID(m_wingBomber);
		const Bool visible = entrance && maverickKnowsAbout(entrance, m_player->getPlayerIndex());
		if (!visible || !wingFinished(lead) || wingDist(*lead->getPosition(), m_wingScanPos) < sqr(1700.0f))
		{
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (obj->getControllingPlayer() != m_player || !wingFinished(obj))
					continue;
				auto scan = obj->findSpecialPowerModuleInterface(SPECIAL_SPY_SATELLITE);
				if (!scan || !scan->isReady())
					continue;
				scan->doSpecialPowerAtLocation(&m_wingScanPos, 0.0f, CMD_FROM_AI);
				m_wingScanUntil = now + 12 * second;
				m_strategy = "Scanning tunnel";
				break;
			}
		}
	}
	// The detector needs a moment to expand. Restore dropped orders only
	// while the building is actually detected and the aircraft is inbound.
	const Bool watching = m_wingScanTarget != INVALID_ID && now < m_wingScanUntil;
	if (followStagedTunnelStrike()) return;
	if (!TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES) && watching && now >= m_wingImpact && m_wingTunnel == INVALID_ID)
	{
		Object *entrance = TheGameLogic->findObjectByID(m_wingScanTarget);
		if (entrance && !entrance->isEffectivelyDead() && m_player->getRelationship(entrance->getTeam()) == ENEMIES &&
			maverickKnowsAbout(entrance, m_player->getPlayerIndex()) && !TheGameLogic->isNoRushProtected(entrance, m_player))
		{
			const ObjectID flightIDs[] = {m_wingBomber, m_wingGuard[0], m_wingGuard[1]};
			for (ObjectID id : flightIDs)
			{
				Object *jet = TheGameLogic->findObjectByID(id);
				if (!wingFinished(jet) || !jet->isAirborneTarget() || jet->getControllingPlayer() != m_player ||
					!jet->getAI() || jet->getAI()->isAttacking() || !jet->getCurrentWeapon() ||
					jet->getCurrentWeapon()->getRemainingAmmo() == 0 || wingDist(*jet->getPosition(),m_wingScanPos)<sqr(380.0f) ||
					!wingFinished(TheGameLogic->findObjectByID(jet->getProducerID())) ||
					jet->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET,entrance,CMD_FROM_AI)<ATTACKRESULT_POSSIBLE_AFTER_MOVING)
					continue;
				jet->getAI()->aiAttackObject(entrance,NO_MAX_SHOTS_LIMIT,CMD_FROM_AI);
				if (id == m_wingBomber)
				{
					// After a scan reacquires the lead, stagger the escorts again.
					// They may already be well into their approach.
					m_wingTunnel = m_wingScanTarget;
					m_wingImpact = now + (wingDist(*jet->getPosition(), m_wingScanPos) > sqr(1800.0f) ? 2u : 1u) * second;
					break;
				}
			}
		}
	}
	// The aircraft all target the same entrance. The follow-up must hit
	// the structure itself, never the ground or individual passengers.
	if (TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES) && m_wingTunnel != INVALID_ID)
	{
		Object *target = TheGameLogic->findObjectByID(m_wingTunnel);
		Object *lead = TheGameLogic->findObjectByID(m_wingBomber);
		const Bool expired = now >= m_wingNext || !target || target->isEffectivelyDead() ||
		    m_player->getRelationship(target->getTeam()) != ENEMIES || (!m_wingImpact && !wingFinished(lead));
		if (!expired && !m_wingImpact) return;
		for (Int i = 0; i < 2; ++i)
		{
			Object *jet = TheGameLogic->findObjectByID(m_wingGuard[i]);
			if (!wingFinished(jet) || !jet->getAI() || jet->getControllingPlayer() != m_player || expired)
			{ m_wingGuard[i] = INVALID_ID; continue; }
			const Weapon *weapon = jet->getCurrentWeapon();
			if (!weapon || !weapon->getRemainingAmmo()) { m_wingGuard[i] = INVALID_ID; continue; }
			const Real distance = WWMath::Sqrtf(wingDist(*jet->getPosition(), *target->getPosition()));
			const Real reach = weapon->getAttackRange(jet);
			const Real travel = WWMath::Div_Safe(max(0.0f, distance - reach), 175.0f) * second;
			const Real missile = WWMath::Div_Safe(min(distance, reach), max(1.0f, weapon->getTemplate()->getWeaponSpeed()));
			if (now + UnsignedInt(travel + missile) < m_wingImpact) continue;
			if (maverickKnowsAbout(target, m_player->getPlayerIndex()) && !TheGameLogic->isNoRushProtected(target, m_player) &&
			    jet->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, target, CMD_FROM_AI) >= ATTACKRESULT_POSSIBLE_AFTER_MOVING)
			{
				jet->getAI()->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
				if (TheGlobalData->m_aiTrace) printf("GX_BUSTER_FOLLOW %u %d %d %d %u\n", now, m_player->getPlayerIndex(), int(jet->getID()), int(target->getID()), m_wingImpact);
			}
			m_wingGuard[i] = INVALID_ID;
		}
		if (m_wingGuard[0] == INVALID_ID && m_wingGuard[1] == INVALID_ID)
		{
			m_wingTunnel = INVALID_ID;
			m_wingNext = now + second;
		}
		return;
	}
	if (m_wingTunnel != INVALID_ID && now >= m_wingImpact)
	{
		Object *entrance = TheGameLogic->findObjectByID(m_wingTunnel);
		Object *lead = TheGameLogic->findObjectByID(m_wingBomber);
		const Bool valid = entrance && !entrance->isEffectivelyDead() && wingFinished(lead) &&
			lead->getControllingPlayer() == m_player && m_player->getRelationship(entrance->getTeam()) == ENEMIES &&
			maverickKnowsAbout(entrance, m_player->getPlayerIndex()) && !TheGameLogic->isNoRushProtected(entrance, m_player);
		for (Int i = 0; i < 2; ++i)
		{
			Object *jet = TheGameLogic->findObjectByID(m_wingGuard[i]);
			if (!watching)
				m_wingGuard[i] = INVALID_ID;
			if (!valid || !wingFinished(jet) || !jet->getAI() || jet->getControllingPlayer() != m_player ||
				!jet->getCurrentWeapon() || jet->getCurrentWeapon()->getRemainingAmmo() == 0 ||
				jet->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, entrance, CMD_FROM_AI) < ATTACKRESULT_POSSIBLE_AFTER_MOVING)
				continue;
			jet->getAI()->aiAttackObject(entrance, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			m_strategy = "Tunnel follow-up";
		}
		m_wingTunnel = INVALID_ID;
		m_wingNext = now + second;
	}
}

// GeneralsX @feature Codex 21/12/2026 Idle Air Force Chinooks protect allied assets with their actual PDL radius.
void AIPlayer::wingChinookScreen()
{
	if (m_player->getSide() != "AmericaAirForceGeneral") return;
	std::vector<Object *> centers, anchors, warehouses, guns, assigned;
	static const NameKeyType warehouseKey = NAMEKEY("SupplyWarehouseDockUpdate");
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (!wingFinished(o)) continue;
		if (o->isKindOf(KINDOF_SUPPLY_SOURCE))
		{
			const auto *warehouse = static_cast<const SupplyWarehouseDockUpdate *>(o->findUpdateModule(warehouseKey));
			if (warehouse && warehouse->getBoxesStored() > 0) warehouses.push_back(o);
		}
		if (o->getControllingPlayer() == m_player && o->isKindOf(KINDOF_FS_SUPPLY_CENTER)) centers.push_back(o);
		if (m_player->getRelationship(o->getTeam()) == ALLIES || o->getControllingPlayer() == m_player)
		{
			if (o->isKindOf(KINDOF_FS_AIRFIELD) || o->isKindOf(KINDOF_FS_BASE_DEFENSE)) anchors.push_back(o);
		}
		else if (m_player->getRelationship(o->getTeam()) == ENEMIES && maverickKnowsAbout(o, m_player->getPlayerIndex()) &&
		         o->isKindOf(KINDOF_CAN_ATTACK) && maverickTemplateCanAttackAir(o->getTemplate()) && !maverickTemplateMissileAA(o->getTemplate()))
			guns.push_back(o);
	}
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (!wingFinished(o) || o->getControllingPlayer() != m_player || !o->getAI() ||
		    !o->isKindOf(KINDOF_HARVESTER) || !o->isKindOf(KINDOF_AIRCRAFT)) continue;
		AIUpdateInterface *ai = o->getAI();
		const SupplyTruckAIInterface *supply = ai->getSupplyTruckAIInterface();
		const Real range = wingLaserRange(o->getTemplate());
		if (!supply || range <= 0 || supply->getNumberBoxes() || supply->isCurrentlyFerryingSupplies() || !supply->isAvailableForSupplying()) continue;
		Bool productive = FALSE;
		for (Object *center : centers)
			for (Object *warehouse : warehouses)
				if (wingDist(*center->getPosition(), *warehouse->getPosition()) < sqr(supply->getWarehouseScanDistance())) productive = TRUE;
		if (productive) continue;
		Object *best = nullptr;
		Real dist = 0;
		for (Object *anchor : anchors)
		{
			Bool safe = TRUE;
			for (Object *gun : guns)
				if (wingDist(*anchor->getPosition(), *gun->getPosition()) < sqr(450.0f)) safe = FALSE;
			for (Object *other : assigned)
				if (wingDist(*anchor->getPosition(), other->getAI()->isIdle() ? *other->getPosition() : *other->getAI()->getGoalPosition()) < sqr(range)) safe = FALSE;
			const Real d = wingDist(*o->getPosition(), *anchor->getPosition());
			if (safe && (!best || d < dist)) { best = anchor; dist = d; }
		}
		if (!best) continue;
		Coord3D at = maverickComputeOffsetToward(*best->getPosition(), m_baseCenter, range * 0.35f);
		if (wingDist(*o->getPosition(), at) > sqr(range * 0.3f) &&
		    (ai->isIdle() || wingDist(*ai->getGoalPosition(), at) > sqr(50.0f)))
		{
			ai->aiMoveToPosition(&at, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace) printf("GX_CHINOOK_SCREEN %u %d %d %d\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), int(o->getID()), int(best->getID()));
		}
		assigned.push_back(o);
	}
}

void AIPlayer::updateWing()
{
	const Bool hostileDawn = TheGameLogic->usesWingStrategy();
	if ((!hostileDawn && !TheGameLogic->followsAIRules(AI_RULES_MASS_STRIKES)) || !isMaverickAI() || !m_baseCenterSet)
		return;
	const auto now = TheGameLogic->getFrame();
	if (!now || now % (LOGICFRAMES_PER_SECOND / 5) != 0)
	{
		// Preserve the five-Hz wing work, but release an assembled strike on
		// its exact simulation frame instead of rounding 1.3 s up to 1.4 s.
		if (TheGameLogic->followsAIRules(AI_RULES_BUSTER_RECOVERY) && m_busterLaunch &&
		    (now == m_busterLaunch + 13 * LOGICFRAMES_PER_SECOND / 10 ||
		     (TheGameLogic->followsAIRules(AI_RULES_FAST_RAID_CREWS) && now == m_busterLaunch + 24 * LOGICFRAMES_PER_SECOND / 10)))
			followStagedTunnelStrike();
		return;
	}
	if (TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES) && now % (5 * LOGICFRAMES_PER_SECOND) == 0)
		wingChinookScreen();
	if (!m_wingRole)
	{
		if (hostileDawn)
			assignWing();
		// Away from Hostile Dawn no flanks cover the base: it comes first.
		else if (now >= 600 * LOGICFRAMES_PER_SECOND)
			assignRaptorWing();
	}
	if (m_wingRole == WingPocket || m_wingRole == WingRaptors)
		wingSorties();
	if (m_wingRole == WingFlank && now % (2 * LOGICFRAMES_PER_SECOND) == 0)
		wingFlank();
}
