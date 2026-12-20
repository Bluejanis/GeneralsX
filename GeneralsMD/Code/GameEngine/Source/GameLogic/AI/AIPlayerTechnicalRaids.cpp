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

// AIPlayerTechnicalRaids.cpp ///////////////////////////////////////////////////////////////////
// GeneralsX @feature ClaudeCode 20/12/2026 Janis: rush openings with a Technical, fast and five seats. Each
// game a GLA AI picks one, so games differ, the unusual ones more often against people:
//  - Hijacker rush (Stealth General, who trains Hijackers without a Palace): two Hijackers for the dozers
//    and three rocket soldiers for the supply trucks, dropped beside the enemy's supply, not its Command Center.
//  - Rocket rush: five rocket soldiers for dozers and supply trucks, best against China, whose trucks drive.
//  - Demolition rush: five Terrorists to a building nothing guards, before the base has defenses at its entries.
//  - Or none, the ordinary start.
// The pick comes from the game's seed and the player's number: the same on every machine and after a load,
// with no random draw taken. The raid keeps no state either: only Technicals and infantry of the player's own
// default team take part, never those of the EA team scripts, so saved games keep their format.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"
#include "Common/ActionManager.h"
#include "Common/RandomValue.h"
#include "GameLogic/PartitionManager.h"

using namespace MaverickAI;

namespace
{
const UnsignedInt RAID_FIRST_TRAIN = 45;	// seconds
const UnsignedInt RAID_LAST_LAUNCH = 360;
const UnsignedInt RAID_END = 600;

Bool named(const Object *o, const char *part)
{
	return strstr(o->getTemplate()->getName().str(), part) != nullptr;
}

Bool isTechnical(const Object *o)
{
	return o->isKindOf(KINDOF_VEHICLE) && named(o, "Technical") && o->getContain() != nullptr;
}

Bool isRocket(const Object *o)
{
	return named(o, "TunnelDefender");
}

// Still driving to a detour waypoint well off the drop point: a new order would only start the detour over.
Bool onDetour(const Object *ride, const Coord3D &drop)
{
	const AIUpdateInterface *ai = ride->getAI();
	const Coord3D *goal = ai ? ai->getGoalPosition() : nullptr;
	return goal && ai->isMoving() && sqr(goal->x - drop.x) + sqr(goal->y - drop.y) > sqr(500.0f) &&
	       sqr(goal->x - ride->getPosition()->x) + sqr(goal->y - ride->getPosition()->y) > sqr(150.0f);
}

Bool dozerArmy(const Player *p)
{
	return p->getSide().startsWith("America") || p->getSide().startsWith("China");
}

// The passengers a raid wants: Hijackers, rocket soldiers, Terrorists.
void cargoFor(AIPlayer::Opening opening, Int *hijackers, Int *rockets, Int *terrorists)
{
	*hijackers = opening == AIPlayer::OPENING_HIJACK_RUSH ? 2 : 0;
	*rockets = opening == AIPlayer::OPENING_HIJACK_RUSH ? 3 : opening == AIPlayer::OPENING_ROCKET_RUSH ? 5 : 0;
	*terrorists = opening == AIPlayer::OPENING_DEMOLITION_RUSH ? 5 : 0;
}
}

// This game's opening for this player.
AIPlayer::Opening AIPlayer::gameOpening() const
{
	if (!TheGameLogic->followsAIRules(AI_RULES_TECHNICAL_RAIDS) || !m_player->getSide().startsWith("GLA"))
		return OPENING_NORMAL;
	Bool vsDozers = FALSE, vsChina = FALSE, vsHuman = FALSE;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *p = ThePlayerList->getNthPlayer(i);
		if (!p || p == m_player || !p->isPlayableSide() || m_player->getRelationship(p->getDefaultTeam()) != ENEMIES)
			continue;
		vsDozers = vsDozers || dozerArmy(p);
		vsChina = vsChina || p->getSide().startsWith("China");
		vsHuman = vsHuman || p->getPlayerType() == PLAYER_HUMAN;
	}
	Opening choices[6];
	Int count = 0;
	choices[count++] = OPENING_NORMAL;
	if (!vsHuman)
		choices[count++] = OPENING_NORMAL;
	if (vsDozers && m_player->getSide() == "GLAStealthGeneral")
		choices[count++] = OPENING_HIJACK_RUSH;
	if (vsDozers)
		choices[count++] = OPENING_ROCKET_RUSH;
	if (vsChina)
		choices[count++] = OPENING_ROCKET_RUSH;
	choices[count++] = OPENING_DEMOLITION_RUSH;
	const UnsignedInt mix = (GetGameLogicRandomSeed() ^ (0x9E3779B9u * UnsignedInt(m_player->getPlayerIndex() + 1))) * 2654435761u;
	return choices[(mix >> 16) % UnsignedInt(count)];
}

// Where the raid drops its passengers. Hijackers and rockets: beside the nearest enemy supply truck or dozer
// known to the Technical, so after one pile it goes on to the next where trucks work; with none known it looks
// at the main pile of the closest dozer army's base first (Janis), then at its other piles. 'prey' tells which it is.
// Demolition: beside the building it means to blow up, or, with none known yet, outside the nearest enemy base.
Bool AIPlayer::raidDropPoint(Opening opening, const Coord3D &from, Coord3D *drop, Bool *prey, Bool *searching) const
{
	*prey = FALSE;
	*searching = FALSE;
	const Int me = m_player->getPlayerIndex();
	if (opening == OPENING_DEMOLITION_RUSH)
	{
		const Object *target = demolitionTarget(from);
		if (target)
		{
			*prey = TRUE;
			*drop = maverickComputeOffsetToward(*target->getPosition(), from, 60.0f);
			return TRUE;
		}
	}
	Coord3D base;
	Bool found = FALSE;
	Real best = 0.0f;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		Coord3D start;
		if (!p || p == m_player || !p->isPlayerActive() || !p->isPlayableSide() || m_player->getRelationship(p->getDefaultTeam()) != ENEMIES ||
		    (opening != OPENING_DEMOLITION_RUSH && !dozerArmy(p)) || !maverickStartPositionLoc(p->getMpStartIndex(), &start))
			continue;
		const Real d = wingDist(start, m_baseCenter);
		if (found && d >= best)
			continue;
		found = TRUE;
		best = d;
		base = start;
	}
	if (!found)
		return FALSE;
	// The base's main supply pile: the one nearest its start.
	const Object *primary = nullptr;
	Real primaryDist = sqr(1000.0f);
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->isKindOf(KINDOF_SUPPLY_SOURCE) && !o->isEffectivelyDead() && wingDist(*o->getPosition(), base) < primaryDist)
		{
			primary = o;
			primaryDist = wingDist(*o->getPosition(), base);
		}
	if (opening != OPENING_DEMOLITION_RUSH)
	{
		// Trucks already seen go first, the nearest wherever they are; with none seen it looks at the main pile.
		Real bestScore = 0.0f;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->isEffectivelyDead() || !o->isKindOf(KINDOF_VEHICLE) || o->isAirborneTarget() || !(o->isKindOf(KINDOF_HARVESTER) || o->isKindOf(KINDOF_DOZER)) ||
			    m_player->getRelationship(o->getTeam()) != ENEMIES || !maverickKnowsAbout(o, me))
				continue;
			const Real d = wingDist(*o->getPosition(), from);
			if (d > sqr(3000.0f))
				continue;
			const Real score = d;
			if (*prey && score >= bestScore)
				continue;
			bestScore = score;
			*prey = TRUE;
			*drop = maverickComputeOffsetToward(*o->getPosition(), from, 100.0f);
		}
		if (*prey)
		{
			drop->z = TheTerrainLogic->getGroundHeight(drop->x, drop->y);
			return TRUE;
		}
	}
	// Janis: the base is hidden, but what the raid wants is in it somewhere. Look: the nearest spot never seen yet,
	// else one out of sight now, by the supply piles first, then on two rings round the enemy start. Arriving
	// there drops no one.
	Int bestLook = -1;
	Real lookDist = 0.0f;
	// Janis: supply buildings stand by the supply piles, so the piles near that base are looked at first.
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (!o->isKindOf(KINDOF_SUPPLY_SOURCE) || o->isEffectivelyDead() || wingDist(*o->getPosition(), base) > sqr(900.0f))
			continue;
		const CellShroudStatus seen = ThePartitionManager->getShroudStatusForPlayer(me, o->getPosition());
		const Int look = (seen == CELLSHROUD_SHROUDED ? 4 : seen == CELLSHROUD_FOGGED ? 3 : 0) + (seen != CELLSHROUD_CLEAR && o == primary ? 2 : 0);
		const Real d = wingDist(*o->getPosition(), from);
		if (look == 0 || look < bestLook || (look == bestLook && d >= lookDist))
			continue;
		bestLook = look;
		lookDist = d;
		*drop = maverickComputeOffsetToward(*o->getPosition(), base, 120.0f);
		drop->z = TheTerrainLogic->getGroundHeight(drop->x, drop->y);
	}
	for (Int ring = 0; ring < 2 && bestLook < 3; ++ring)
	{
		const Real radius = ring == 0 ? 280.0f : 520.0f;
		const Int points = ring == 0 ? 6 : 10;
		for (Int k = 0; k < points; ++k)
		{
			const Real angle = (2.0f * PI * k) / points;
			Coord3D at = { base.x + radius * Cos(angle), base.y + radius * Sin(angle), 0.0f };
			Region3D extent;
			TheTerrainLogic->getExtent(&extent);
			if (at.x < extent.lo.x + 50.0f || at.y < extent.lo.y + 50.0f || at.x > extent.hi.x - 50.0f || at.y > extent.hi.y - 50.0f)
				continue;
			const CellShroudStatus seen = ThePartitionManager->getShroudStatusForPlayer(me, &at);
			const Int look = seen == CELLSHROUD_SHROUDED ? 2 : seen == CELLSHROUD_FOGGED ? 1 : 0;
			const Real d = wingDist(at, from);
			if (look == 0 || look < bestLook || (look == bestLook && d >= lookDist))
				continue;
			bestLook = look;
			lookDist = d;
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			*drop = at;
		}
	}
	if (bestLook > 0)
	{
		*searching = TRUE;
		return TRUE;
	}
	if (opening == OPENING_DEMOLITION_RUSH)
		*drop = maverickComputeOffsetToward(base, m_baseCenter, 450.0f);
	else
		*drop = primary ? maverickComputeOffsetToward(*primary->getPosition(), base, 120.0f) : maverickComputeOffsetToward(base, m_baseCenter, 350.0f);
	drop->z = TheTerrainLogic->getGroundHeight(drop->x, drop->y);
	return TRUE;
}

namespace
{
// Janis: Terrorists do best against a war factory; two are enough for a power plant.
Int demolitionRank(const Object *o)
{
	return o->isKindOf(KINDOF_FS_WARFACTORY) ? 3 : o->isKindOf(KINDOF_FS_POWER) ? 2 :
	    (o->isKindOf(KINDOF_FS_SUPPLY_CENTER) || o->isKindOf(KINDOF_FS_SUPPLY_DROPZONE)) ? 1 : 0;
}

Int terroristsNeeded(const Object *o)
{
	return o->isKindOf(KINDOF_FS_WARFACTORY) ? 5 : o->isKindOf(KINDOF_FS_POWER) ? 2 : 3;
}
}

// The enemy building to blow up: a war factory first, then a power plant, a supply building, then by cost, of
// those no known gun or army covers, nor the way there.
Object *AIPlayer::demolitionTarget(const Coord3D &from) const
{
	const Int me = m_player->getPlayerIndex();
	Object *best = nullptr;
	Int bestScore = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (!o->isKindOf(KINDOF_STRUCTURE) || o->isEffectivelyDead() || m_player->getRelationship(o->getTeam()) != ENEMIES ||
		    !maverickKnowsAbout(o, me) || !o->getControllingPlayer() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			continue;
		const Int score = demolitionRank(o) * 10000 + o->getTemplate()->calcCostToBuild(o->getControllingPlayer());
		if (score <= bestScore || m_influence.enemyAt(o->getPosition()->x, o->getPosition()->y) > 0.0f ||
		    threatAlong(from, *o->getPosition(), FALSE) > 0.0f)
			continue;
		best = o;
		bestScore = score;
	}
	return best;
}

void AIPlayer::doTechnicalRaids()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_TECHNICAL_RAIDS) || !m_baseCenterSet || !m_player->getSide().startsWith("GLA"))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	if (now < RAID_FIRST_TRAIN * second || now > RAID_END * second || (now + 13 * m_player->getPlayerIndex()) % (2 * second) != 0)
		return;
	const Opening opening = gameOpening();
	if (opening == OPENING_NORMAL)
		return;
	const Int me = m_player->getPlayerIndex();
	const Team *own = m_player->getDefaultTeam();
	const Real homeSqr = sqr(m_baseRadius * 1.5f);
	if (now < (RAID_FIRST_TRAIN + 2) * second && TheGlobalData->m_aiTrace)
		printf("GX_OPENING %u %d %d\n", now, me, int(opening));
	Int wantHijackers, wantRockets, wantTerrorists;
	cargoFor(opening, &wantHijackers, &wantRockets, &wantTerrorists);

	// The Technicals of our own team: one waiting at home to fill, raids out.
	Object *ride = nullptr;
	Int riding = 0;
	Bool raidOut = FALSE;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getTeam() != own || o->isEffectivelyDead() || !o->getAI() || !isTechnical(o))
			continue;
		const Bool home = wingDist(*o->getPosition(), m_baseCenter) < homeSqr;
		const Int aboard = o->getContain()->getContainCount();
		AIUpdateInterface *ai = o->getAI();
		if (home && aboard > 0 && ai->isIdle() && now > RAID_LAST_LAUNCH * second)
		{
			// The openings are over: whoever rode home gets out and rejoins the army.
			ai->aiEvacuate(FALSE, CMD_FROM_AI);
			continue;
		}
		if (home && aboard < o->getContain()->getContainMax() && !(aboard > 0 && ai->isMoving()))
		{
			if (!ride || aboard > riding)
			{
				ride = o;
				riding = aboard;
			}
			continue;
		}
		if (aboard == 0)
		{
			// Emptied out in the field: while it knows of trucks elsewhere it waits for its raiders to climb back
			// in; otherwise it drives home and they stay to harass.
			Coord3D next;
			Bool elsewhere = FALSE, looking = FALSE;
			Bool waiting = FALSE;
			if (!home && raidDropPoint(opening, *o->getPosition(), &next, &elsewhere, &looking) && elsewhere)
				elsewhere = wingDist(next, *o->getPosition()) > sqr(600.0f);
			for (Object *r = TheGameLogic->getFirstObject(); r && !waiting && !home && elsewhere; r = r->getNextObject())
				waiting = r->getTeam() == own && !r->isEffectivelyDead() && !r->isContained() && (isRocket(r) || named(r, "Hijacker")) &&
				    r->getID() != m_hijackerID && wingDist(*r->getPosition(), *o->getPosition()) < sqr(700.0f);
			if (!home && !waiting && ai->isIdle())
				ai->aiMoveToPosition(&m_baseCenter, CMD_FROM_AI);
			continue;
		}
		raidOut = TRUE;
		const BodyModuleInterface *body = o->getBodyModule();
		const Bool hurt = body && body->getHealth() < 0.6f * body->getMaxHealth();
		Coord3D drop;
		Bool prey = FALSE, searching = FALSE;
		const Bool haveDrop = raidDropPoint(opening, *o->getPosition(), &drop, &prey, &searching);
		const Bool there = haveDrop && !searching && wingDist(*o->getPosition(), drop) < sqr(250.0f);
		// Janis: raiders in an enemy base keep it busy. At the pile with no truck in sight they get out all
		// the same and wait for the trucks the enemy rebuilds; the Technical drives home.
		if ((there && (prey || ai->isIdle())) || (hurt && !home))
		{
			ai->aiEvacuate(FALSE, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_RAID_DROP %u %d %d %d %d\n", now, me, int(o->getID()), int(opening), aboard);
		}
		else if ((ai->isIdle() || prey) && haveDrop && !onDetour(o, drop))
		{
			// Following prey that moves, or a target just found while looking.
			routeMove(o, drop);
			if (TheGlobalData->m_aiTrace)
				printf("GX_RAID_GO %u %d %d %d %d %.0f %.0f\n", now, me, int(o->getID()), int(opening), aboard, drop.x, drop.y);
		}
	}
	// Full at home: go. Not after the opening's time.
	Coord3D drop;
	Bool prey = FALSE, searching = FALSE;
	if (ride && riding >= wantHijackers + wantRockets + wantTerrorists && now <= RAID_LAST_LAUNCH * second &&
	    raidDropPoint(opening, *ride->getPosition(), &drop, &prey, &searching))
	{
		routeMove(ride, drop);
		if (TheGlobalData->m_aiTrace)
			printf("GX_RAID_GO %u %d %d %d %d %.0f %.0f\n", now, me, int(ride->getID()), int(opening), riding, drop.x, drop.y);
		raidOut = TRUE;
		ride = nullptr;
	}

	// Raiders on foot in the field: Hijackers take dozers, else vehicles; rocket soldiers supply trucks, then
	// dozers and vehicles, then the supply building; Terrorists the nearest building, a supply building first.
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getTeam() != own || o->isEffectivelyDead() || o->isContained() || !o->getAI() || !o->getAI()->isIdle() ||
		    o->getID() == m_hijackerID || wingDist(*o->getPosition(), m_baseCenter) < homeSqr)
			continue;
		const Bool thief = named(o, "Hijacker");
		const Bool rocket = isRocket(o);
		const Bool bomber = named(o, "Terrorist");
		if (!thief && !rocket && !bomber)
			continue;
		Object *mark = nullptr;
		Real markWorth = 0.0f;
		for (Object *e = TheGameLogic->getFirstObject(); e; e = e->getNextObject())
		{
			if (e->isEffectivelyDead() || m_player->getRelationship(e->getTeam()) != ENEMIES || !maverickKnowsAbout(e, me) || e->isAirborneTarget())
				continue;
			const Real d = sqrtf(wingDist(*e->getPosition(), *o->getPosition()));
			const Bool vehicle = e->isKindOf(KINDOF_VEHICLE);
			const Bool supply = e->isKindOf(KINDOF_FS_SUPPLY_CENTER) || e->isKindOf(KINDOF_FS_SUPPLY_DROPZONE);
			Real worth = 0.0f;
			if (thief && vehicle && d < 900.0f && TheActionManager->canHijackVehicle(o, e, CMD_FROM_AI))
				worth = (e->isKindOf(KINDOF_DOZER) ? 3000.0f : 1000.0f) - d;
			else if (rocket && d < 600.0f)
				// Janis: supply trucks, then dozers, then tanks and power plants.
				worth = (e->isKindOf(KINDOF_HARVESTER) ? 3000.0f : e->isKindOf(KINDOF_DOZER) ? 2500.0f : vehicle ? 1500.0f :
				         e->isKindOf(KINDOF_FS_POWER) ? 1200.0f : supply ? 800.0f : 0.0f) - d;
			else if (bomber && e->isKindOf(KINDOF_STRUCTURE) && d < 500.0f)
			{
				// Spread out: a building gets only as many Terrorists as it needs.
				Int coming = 0;
				for (Object *t = TheGameLogic->getFirstObject(); t; t = t->getNextObject())
					if (t != o && t->getTeam() == own && named(t, "Terrorist") && t->getAI() && t->getAI()->getGoalObject() == e)
						++coming;
				if (coming < terroristsNeeded(e))
					worth = 1000.0f * (1 + demolitionRank(e)) - d;
			}
			if (worth > markWorth)
			{
				mark = e;
				markWorth = worth;
			}
		}
		if (mark && thief)
			o->getAI()->aiEnter(mark, CMD_FROM_AI);
		else if (mark)
			o->getAI()->aiAttackObject(mark, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		else
		{
			// Nothing left in reach: into our Technical nearby if it knows of trucks elsewhere, else wait by the
			// enemy's supply for the trucks it rebuilds. They do not go home.
			Coord3D next;
			Bool elsewhere = FALSE, looking = FALSE;
			if (raidDropPoint(opening, *o->getPosition(), &next, &elsewhere, &looking) && elsewhere)
				elsewhere = wingDist(next, *o->getPosition()) > sqr(600.0f);
			Object *back = nullptr;
			for (Object *t = TheGameLogic->getFirstObject(); t && !back && !bomber && elsewhere; t = t->getNextObject())
				if (t->getTeam() == own && !t->isEffectivelyDead() && isTechnical(t) && t->getContain()->getContainCount() < UnsignedInt(t->getContain()->getContainMax()) &&
				    wingDist(*t->getPosition(), *o->getPosition()) < sqr(700.0f) && wingDist(*t->getPosition(), m_baseCenter) >= homeSqr &&
				    t->getContain()->isValidContainerFor(o, true))
					back = t;
			if (back)
			{
				o->getAI()->aiEnter(back, CMD_FROM_AI);
				if (TheGlobalData->m_aiTrace)
					printf("GX_RAID_REBOARD %u %d %d %s %d\n", now, me, int(o->getID()), o->getTemplate()->getName().str(), int(back->getID()));
			}
			else if (!bomber)
			{
				const Object *depot = nullptr;
				Real depotDist = sqr(1500.0f);
				for (Object *e = TheGameLogic->getFirstObject(); e; e = e->getNextObject())
					if (!e->isEffectivelyDead() && (e->isKindOf(KINDOF_FS_SUPPLY_CENTER) || e->isKindOf(KINDOF_FS_SUPPLY_DROPZONE)) &&
					    m_player->getRelationship(e->getTeam()) == ENEMIES && maverickKnowsAbout(e, me) && wingDist(*e->getPosition(), *o->getPosition()) < depotDist)
					{
						depot = e;
						depotDist = wingDist(*e->getPosition(), *o->getPosition());
					}
				if (depot && depotDist > sqr(150.0f))
				{
					Coord3D wait = maverickComputeOffsetToward(*depot->getPosition(), *o->getPosition(), 120.0f);
					o->getAI()->aiMoveToPosition(&wait, CMD_FROM_AI);
				}
			}
			continue;
		}
		if (TheGlobalData->m_aiTrace)
			printf("GX_RAID_STRIKE %u %d %d %s %d %s\n", now, me, int(o->getID()), o->getTemplate()->getName().str(), int(mark->getID()), mark->getTemplate()->getName().str());
	}

	// Fill the next raid: a Technical, then its passengers, who board it at home. One raid out at a time.
	if (raidOut || now > RAID_LAST_LAUNCH * second)
		return;
	Int queued = 0;
	if (!ride)
	{
		const ThingTemplate *technical = buildableUnit("VehicleTechnical", &queued);
		if (technical && !queued)
			queueMaverickDefaultTeamUnit(technical, FALSE);
		return;
	}
	const char *parts[3] = { "Hijacker", "TunnelDefender", "Terrorist" };
	const Int wants[3] = { wantHijackers, wantRockets, wantTerrorists };
	for (Int k = 0; k < 3; ++k)
	{
		if (wants[k] == 0)
			continue;
		Int have = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTeam() == own && !o->isEffectivelyDead() && named(o, parts[k]) && o->getID() != m_hijackerID &&
			    (o->getContainedBy() == ride || wingDist(*o->getPosition(), m_baseCenter) < homeSqr))
				++have;
		queued = 0;
		const ThingTemplate *unit = buildableUnit(parts[k], &queued);
		if (unit && have + queued < wants[k])
			queueMaverickDefaultTeamUnit(unit, FALSE);
		Int seats = wants[k];
		for (Object *o = TheGameLogic->getFirstObject(); o && seats > 0; o = o->getNextObject())
		{
			if (o->getTeam() != own || o->isEffectivelyDead() || !o->getAI() || !named(o, parts[k]) || o->getID() == m_hijackerID)
				continue;
			if (o->getContainedBy() == ride)
			{
				--seats;
				continue;
			}
			if (o->isContained() || o->getAI()->isAttacking() || wingDist(*o->getPosition(), m_baseCenter) >= homeSqr ||
			    !ride->getContain()->isValidContainerFor(o, true))
				continue;
			--seats;
			if (o->getAI()->getGoalObject() == ride)
				continue;
			o->getAI()->aiEnter(ride, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_RAID_LOAD %u %d %d %s %d\n", now, me, int(o->getID()), o->getTemplate()->getName().str(), int(ride->getID()));
		}
	}
}
