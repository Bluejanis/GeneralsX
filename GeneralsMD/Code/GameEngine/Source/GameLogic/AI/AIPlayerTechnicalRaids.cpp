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

// Never treat a defensive building as a raid objective.
Bool isRaidDefense(const Object *o)
{
	return o->isKindOf(KINDOF_STRUCTURE) &&
	    (o->isKindOf(KINDOF_FS_BASE_DEFENSE) || o->isKindOf(KINDOF_TECH_BASE_DEFENSE) ||
	     o->isKindOf(KINDOF_CAN_ATTACK) || (o->getContain() && o->getContain()->isTunnelContain()));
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
	if (TheGameLogic->followsAIRules(AI_RULES_RAID_WITHDRAWAL))
		if (const BodyModuleInterface *body=o->getBodyModule())
			return max(1,Int(WWMath::Ceilf(body->getHealth()/500.0f)));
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
		if (TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES) && TheGameLogic->getFrame() >= RAID_END * LOGICFRAMES_PER_SECOND &&
		    (demolitionRank(o) == 0 || TheGameLogic->isNoRushProtected(o, m_player))) continue;
		if (TheGameLogic->followsAIRules(AI_RULES_RAID_RECON) && isRaidDefense(o)) continue;
		Int rank = demolitionRank(o);
		// A three-person opening payload should prefer a target it can finish.
		if (TheGameLogic->followsAIRules(AI_RULES_FAST_RAID_CREWS) && TheGameLogic->getFrame() < 240u * LOGICFRAMES_PER_SECOND &&
		    rank == 3) rank = 0;
		const Int score = rank * 10000 + o->getTemplate()->calcCostToBuild(o->getControllingPlayer());
		if (score <= bestScore || m_influence.enemyAt(o->getPosition()->x, o->getPosition()->y) > 0.0f ||
		    threatAlong(from, *o->getPosition(), FALSE) > 0.0f)
			continue;
		best = o;
		bestScore = score;
	}
	return best;
}

Bool AIPlayer::reservedDemoRaidUnit(ObjectID id) const
{
	if (id != INVALID_ID && id == m_raidAbortRide &&
	    TheGameLogic->followsAIRules(AI_RULES_HIJACK_RETREAT) && TheGameLogic->getFrame() < m_raidAbortUntil)
		return TRUE;
	if (TheGameLogic->followsAIRules(AI_RULES_SPLIT_DEMO_RAID) && id!=INVALID_ID)
	{
		if (id==m_demoContinueRide && (!TheGameLogic->followsAIRules(AI_RULES_RAID_CLEARANCE) ||
		    (m_demoRaidStart && TheGameLogic->getFrame()<m_demoRaidStart+90u*LOGICFRAMES_PER_SECOND) ||
		    TheGameLogic->getFrame()<m_demoPreviousUntil+45u*LOGICFRAMES_PER_SECOND)) return TRUE;
		if (TheGameLogic->getFrame()<m_demoPreviousUntil)
			for (ObjectID crew:m_demoPreviousCrew) if (id==crew) return TRUE;
	}
	if (!TheGameLogic->followsAIRules(AI_RULES_RAID_HANDOFF) || id == INVALID_ID || !m_demoRaidStart)
		return FALSE;
	const UnsignedInt elapsed = TheGameLogic->getFrame() - m_demoRaidStart;
	if (id == m_demoRaidRide && elapsed < 90u * LOGICFRAMES_PER_SECOND) return TRUE;
	if (elapsed < (TheGameLogic->followsAIRules(AI_RULES_RAID_CLEARANCE)?25u:15u) * LOGICFRAMES_PER_SECOND && m_demoRaidTarget != INVALID_ID)
		for (ObjectID crew : m_demoRaidCrew)
			if (id == crew) return TRUE;
	return FALSE;
}

Bool AIPlayer::holdsDemoRaidFire(ObjectID id) const
{
	if (!TheGameLogic->followsAIRules(AI_RULES_DEMO_HOLD_FIRE) || id==INVALID_ID || !m_demoRaidStart ||
	    m_demoRaidReleased || m_demoRaidTarget==INVALID_ID ||
	    TheGameLogic->getFrame()-m_demoRaidStart>=25u*LOGICFRAMES_PER_SECOND) return FALSE;
	if (id==m_demoRaidRide) return TRUE;
	for (ObjectID crew:m_demoRaidCrew) if (id==crew) return TRUE;
	return FALSE;
}

void AIPlayer::doTechnicalRaids()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_TECHNICAL_RAIDS) || !m_baseCenterSet || !m_player->getSide().startsWith("GLA"))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	// GeneralsX @feature Codex 21/12/2026 Late demolition is a transport raid, not a frontal infantry wave.
	if (TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES) && now >= RAID_END * second)
	{
		if ((now + 13 * m_player->getPlayerIndex()) % (5 * second) != 0) return;
		Object *ride = nullptr;
		std::vector<Object *> terrorists;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || !o->getAI() || o->isContained()) continue;
			if (isTechnical(o) && (!ride || o->getContain()->getContainCount() > ride->getContain()->getContainCount())) ride = o;
			else if (named(o, "Terrorist")) terrorists.push_back(o);
		}
		Object *target = demolitionTarget(ride ? *ride->getPosition() : m_baseCenter);
		if (target && (demolitionRank(target) == 0 || TheGameLogic->isNoRushProtected(target, m_player))) target = nullptr;
		Coord3D drop = {};
		if (target && ride)
		{
			drop = maverickComputeOffsetToward(*target->getPosition(), *ride->getPosition(), 85.0f);
			if (!TheAI->pathfinder()->clientSafeQuickDoesPathExist(ride->getAI()->getLocomotorSet(), ride->getPosition(), &drop)) target = nullptr;
		}
		if (!target)
		{
			for (Object *o : terrorists)
				if (!o->getAI()->isMoving() || o->getAI()->getCurrentVictim() || wingDist(*o->getAI()->getGoalPosition(), m_baseCenter) > sqr(80.0f))
					o->getAI()->aiMoveToPosition(&m_baseCenter, CMD_FROM_AI);
			if (ride && wingDist(*ride->getPosition(), m_baseCenter) > sqr(250.0f) &&
			    (!ride->getAI()->isMoving() || wingDist(*ride->getAI()->getGoalPosition(), m_baseCenter) > sqr(80.0f)))
				ride->getAI()->aiMoveToPosition(&m_baseCenter, CMD_FROM_AI);
			return;
		}
		const Int money = m_player->getMoney()->countMoney();
		Int queued = 0;
		if (!ride)
		{
			if (money >= 2000)
				if (const ThingTemplate *unit = buildableUnit("Technical", &queued))
					if (!queued) queueMaverickDefaultTeamUnit(unit, FALSE);
			return;
		}
		const Int required = terroristsNeeded(target);
		const Int aboard = ride->getContain()->getContainCount();
		// At the drop site, attack only from a reachable position after leaving the vehicle.
		if (wingDist(*ride->getPosition(), drop) < sqr(160.0f))
		{
			if (aboard) ride->getAI()->aiEvacuate(FALSE, CMD_FROM_AI);
			for (Object *o : terrorists)
				if (wingDist(*o->getPosition(), drop) < sqr(250.0f) &&
				    TheAI->pathfinder()->clientSafeQuickDoesPathExist(o->getAI()->getLocomotorSet(), o->getPosition(), &drop))
					o->getAI()->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			return;
		}
		if (aboard >= required)
		{
			if (!onDetour(ride, drop)) routeMove(ride, drop);
			if (TheGlobalData->m_aiTrace) printf("GX_LATE_DEMO_RAID %u %d %d %d %d\n", now, m_player->getPlayerIndex(), int(ride->getID()), int(target->getID()), aboard);
			return;
		}
		Int boarding = 0;
		for (Object *o : terrorists)
		{
			if (o->getAI()->getEnterTarget() == ride) { ++boarding; continue; }
			if (aboard + boarding < required && wingDist(*o->getPosition(), *ride->getPosition()) < sqr(700.0f) &&
			    ride->getContain()->isValidContainerFor(o, true))
			{
				o->getAI()->aiEnter(ride, CMD_FROM_AI);
				++boarding;
			}
		}
		if (aboard + boarding < required && money >= 1000)
			if (const ThingTemplate *unit = buildableUnit("Terrorist", &queued))
				if (!queued) queueMaverickDefaultTeamUnit(unit, FALSE);
		if (boarding && !ride->getAI()->isIdle()) ride->getAI()->aiIdle(CMD_FROM_AI);
		return;
	}
	const Bool fast = TheGameLogic->followsAIRules(AI_RULES_FAST_RAID_CREWS);
	const Bool recon = TheGameLogic->followsAIRules(AI_RULES_RAID_RECON);
	const Bool withdrawal = TheGameLogic->followsAIRules(AI_RULES_RAID_WITHDRAWAL);
	const Bool handoff = TheGameLogic->followsAIRules(AI_RULES_RAID_HANDOFF);
	const Bool hijackRetreatRule = TheGameLogic->followsAIRules(AI_RULES_HIJACK_RETREAT);
	const UnsignedInt firstTrain = fast ? 20 : RAID_FIRST_TRAIN;
	const UnsignedInt lastLaunch = fast ? 180 : RAID_LAST_LAUNCH;
	if (now < firstTrain * second || now > RAID_END * second || (now + 13 * m_player->getPlayerIndex()) % ((fast ? 1 : 2) * second) != 0)
		return;
	const Opening opening = gameOpening();
	if (opening == OPENING_NORMAL)
		return;
	const Bool muster = TheGameLogic->followsAIRules(AI_RULES_RAID_MUSTER) &&
	    (!hijackRetreatRule || opening == OPENING_HIJACK_RUSH);
	const Bool hijackRetreat = hijackRetreatRule && opening == OPENING_HIJACK_RUSH;
	const Bool accelerate = TheGameLogic->followsAIRules(AI_RULES_RAID_ACCELERATION);
	const Bool profile = TheGameLogic->followsAIRules(AI_RULES_RAID_PROFILE);
	const Bool validated = TheGameLogic->followsAIRules(AI_RULES_VALIDATED_RAID_PROFILE);
	const Bool earlyBatch = profile && !validated;
	const Bool splitDemo=TheGameLogic->followsAIRules(AI_RULES_SPLIT_DEMO_RAID);
	const Bool clearance=TheGameLogic->followsAIRules(AI_RULES_RAID_CLEARANCE);
	const Bool holdFire=TheGameLogic->followsAIRules(AI_RULES_DEMO_HOLD_FIRE);
	const Bool blastRoute=TheGameLogic->followsAIRules(AI_RULES_DEMO_BLAST_ROUTE);
	const Bool releasedBlastRoute=TheGameLogic->followsAIRules(AI_RULES_DEMO_BLAST_ROUTE_RELEASE);
	const Int me = m_player->getPlayerIndex();
	const Team *own = m_player->getDefaultTeam();
	const Real homeSqr = sqr(m_baseRadius * 1.5f);
	if (now < (firstTrain + 2) * second && TheGlobalData->m_aiTrace)
		printf("GX_OPENING %u %d %d\n", now, me, int(opening));
	Int wantHijackers, wantRockets, wantTerrorists;
	cargoFor(opening, &wantHijackers, &wantRockets, &wantTerrorists);
	// A single stealth Hijacker can start immediately once its barracks is
	// ready. The alternative opening does not recruit a dedicated vehicle.
	if (useWalkingHijack())
	{
		if (now <= lastLaunch*second && m_earlyFootHijacker==INVALID_ID)
		{
			for (Object *r=TheGameLogic->getFirstObject();r;r=r->getNextObject())
				if (r->getTeam()==own && !r->isEffectivelyDead() && !r->isContained() &&
				    r->isKindOf(KINDOF_INFANTRY) && named(r,"InfantryHijacker") && r->getAI())
				{
					m_earlyFootHijacker=m_hijackerID=r->getID();
					if (TheGlobalData->m_aiTrace)
						printf("GX_FOOT_HIJACK_START %u %d %d\n",now,me,int(r->getID()));
					return;
				}
			Int queued=0;
			const ThingTemplate *thief=buildableUnit("InfantryHijacker",&queued);
			if (queued && TheGameLogic->followsAIRules(AI_RULES_WALK_HIJACK_PRIORITY) && !m_earlyFootOrderFrame)
				m_earlyFootOrderFrame=now;
			if (thief && !queued && queueMaverickDefaultTeamUnit(thief,FALSE))
			{
				if (TheGameLogic->followsAIRules(AI_RULES_WALK_HIJACK_PRIORITY)) m_earlyFootOrderFrame=now;
				if (TheGlobalData->m_aiTrace) printf("GX_FOOT_HIJACK_RECRUIT %u %d\n",now,me);
			}
		}
		return;
	}
	if (fast && opening == OPENING_DEMOLITION_RUSH) wantTerrorists = splitDemo && now<135u*second ? 4 : 3;
	if (fast && opening == OPENING_ROCKET_RUSH) wantRockets = withdrawal ? 3 : 4;
	if (muster && opening == OPENING_HIJACK_RUSH) { wantHijackers = 1; wantRockets = accelerate && !profile ? 1 : 2; }
	const Bool safeRaids = TheGameLogic->followsAIRules(AI_RULES_REFINED_STAGING);
	// In compact 1v1s a direct approach is short, but can lead straight
	// through the defensive front. Let the raid search a reachable side.
	Bool compactDemo=FALSE;
	if (accelerate && opening==OPENING_DEMOLITION_RUSH && soleEnemyHasDozers())
		for (Int i=0;i<ThePlayerList->getPlayerCount();++i)
		{
			Player *p=ThePlayerList->getNthPlayer(i);
			Coord3D start;
			if (p && p!=m_player && p->isPlayerActive() && p->isPlayableSide() &&
			    m_player->getRelationship(p->getDefaultTeam())==ENEMIES &&
			    maverickStartPositionLoc(p->getMpStartIndex(),&start) &&
			    wingDist(start,m_baseCenter)<sqr(1600.0f)) compactDemo=TRUE;
		}
	const Bool compactLock=profile && compactDemo;
	const Bool retreatReserved=hijackRetreat || compactLock || (splitDemo && opening==OPENING_DEMOLITION_RUSH);
	const Bool testFlanks = handoff ? TRUE : withdrawal ? !TheGameLogic->followsAIRules(AI_RULES_TEST_DIRECT_RECON) : recon ? TheGameLogic->followsAIRules(AI_RULES_TEST_RECON_FLANKS) : fast ? TheGameLogic->followsAIRules(AI_RULES_TEST_TRAVERSABLE_FLANKS) : TheGameLogic->followsAIRules(AI_RULES_BUSTER_RESERVE) ? TheGameLogic->followsAIRules(AI_RULES_TEST_RESERVE_FLANKS) :
	    TheGameLogic->followsAIRules(AI_RULES_BUSTER_RECOVERY) ? TheGameLogic->followsAIRules(AI_RULES_TEST_RECOVERY_FLANKS) :
	    safeRaids ? TheGameLogic->followsAIRules(AI_RULES_TEST_SAFE_FLANKS) :
	    TheGameLogic->followsAIRules(AI_RULES_TEST_FORWARD_FLANKS);
	const Bool escapeFlanks = fast ? TRUE : TheGameLogic->followsAIRules(AI_RULES_BUSTER_RESERVE) ? TheGameLogic->followsAIRules(AI_RULES_TEST_RESERVE_FLANKS) : TheGameLogic->followsAIRules(AI_RULES_TEST_RECOVERY_FLANKS);
	// Defense avoidance is a hard rejection, not just cheaper than the direct
	// route. Never use fog-hidden structures to plan enemy territory movement.
	struct Defense { Coord3D pos; Real radius; };
	std::vector<Defense> defenses;
	if (safeRaids)
		for (Object *e = TheGameLogic->getFirstObject(); e; e = e->getNextObject())
			if ((wingFinished(e) || (recon && !e->isEffectivelyDead())) && m_player->getRelationship(e->getTeam()) == ENEMIES &&
			    maverickKnowsAbout(e, me) && isRaidDefense(e))
				defenses.push_back({*e->getPosition(), max(200.0f, maverickTemplateMaxWeaponRange(e->getTemplate())) + 100.0f});
	// A gun that is never seen, such as a Stinger Site in the fog, still marks
	// the place where it hit a car. Keep clear of that place for two minutes.
	const Bool hitMemory = TheGameLogic->followsAIRules(AI_RULES_RAID_HIT_MEMORY);
	if (hitMemory && safeRaids)
	{
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getTeam() != own || o->isEffectivelyDead() || !isTechnical(o) || wingDist(*o->getPosition(), m_baseCenter) < homeSqr) continue;
			const BodyModuleInterface *body = o->getBodyModule();
			const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr;
			const DamageInfo *info = body ? body->getLastDamageInfo() : nullptr;
			const Object *source = info ? TheGameLogic->findObjectByID(info->in.m_sourceID) : nullptr;
			if (!hit || *hit + second < now || !source || m_player->getRelationship(source->getTeam()) != ENEMIES) continue;
			// Only a gun that stays put: a building, or soldiers inside one like a Stinger Site's.
			const Object *post = source->getContainedBy() ? source->getContainedBy() : source;
			if (!post->isKindOf(KINDOF_STRUCTURE)) continue;
			FootVisit *oldest = &m_raidHitSpots[0];
			Bool known = FALSE;
			for (FootVisit &spot : m_raidHitSpots)
			{
				if (spot.frame && wingDist(spot.point, *o->getPosition()) < sqr(200.0f)) { spot.frame = now; known = TRUE; }
				if (spot.frame < oldest->frame) oldest = &spot;
			}
			if (!known)
			{
				oldest->point = *o->getPosition(); oldest->frame = now;
				if (TheGlobalData->m_aiTrace)
					printf("GX_RAID_HIT_SPOT %u %d %d %.0f %.0f\n", now, me, int(o->getID()), oldest->point.x, oldest->point.y);
			}
		}
		for (const FootVisit &spot : m_raidHitSpots)
			if (spot.frame && now - spot.frame < 120u * second) defenses.push_back({spot.point, 350.0f});
	}
	auto safeLeg = [&](const Coord3D &from, const Coord3D &to) {
		if (!safeRaids) return TRUE;
		const Real dx = to.x - from.x, dy = to.y - from.y, lenSq = dx * dx + dy * dy;
		for (const Defense &d : defenses)
		{
			const Real vx = d.pos.x - from.x, vy = d.pos.y - from.y;
			const Real dot = vx * dx + vy * dy;
			const Real t = lenSq > 0.0f ? max(0.0f, min(1.0f, dot / lenSq)) : 0.0f;
			const Real radiusSq = sqr(d.radius);
			if (sqr(vx - t * dx) + sqr(vy - t * dy) < radiusSq &&
			    !(wingDist(from, d.pos) < radiusSq && dot <= 0.0f && wingDist(to, d.pos) > wingDist(from, d.pos)))
				return FALSE; // An already exposed vehicle may drive out, not deeper in.
		}
		const Int steps = max(1, Int(WWMath::Sqrtf(lenSq) / 100.0f));
		for (Int i = 1; i <= steps; ++i)
		{
			const Real x = from.x + dx * i / steps, y = from.y + dy * i / steps;
			const Real enemy = m_influence.enemyAt(x, y);
			if (enemy > max(1000.0f, m_influence.friendAt(x, y) * 1.25f) &&
			    enemy >= m_influence.enemyAt(from.x, from.y)) return FALSE;
		}
		return TRUE;
	};
	// A safe departure is not enough: the next route must not take the
	// transport back past the still-live first group or their objective.
	auto liveDemoCrew = [&](const ObjectID (&crew)[5]) {
		for (ObjectID id:crew)
			if (const Object *r=TheGameLogic->findObjectByID(id))
				if (!r->isEffectivelyDead() && !r->isContained() && r->getControllingPlayer()==m_player) return TRUE;
		return FALSE;
	};
	auto previousBlastActive = [&](const Object *vehicle) {
		return blastRoute && now<m_demoPreviousUntil &&
		    (vehicle->getID()==m_demoContinueRide || vehicle->getID()==m_demoRaidRide) &&
		    liveDemoCrew(m_demoPreviousCrew);
	};
	auto raidBlastLeg = [&](const Object *vehicle,const Coord3D &a,const Coord3D &b) {
		if (!blastRoute) return TRUE;
		auto clearCircle = [&](const Coord3D &c) {
			const Real dx=b.x-a.x,dy=b.y-a.y,len=dx*dx+dy*dy;
			const Real vx=c.x-a.x,vy=c.y-a.y,dot=vx*dx+vy*dy;
			const Real t=len>0.0f?max(0.0f,min(1.0f,dot/len)):0.0f;
			const Real radius=sqr(400.0f);
			return sqr(vx-t*dx)+sqr(vy-t*dy)>=radius ||
			       (wingDist(a,c)<radius && dot<=0.0f && wingDist(b,c)>wingDist(a,c));
		};
		auto clearGroup = [&](const ObjectID (&crew)[5],ObjectID target) {
			if (!liveDemoCrew(crew)) return TRUE;
			if (const Object *t=TheGameLogic->findObjectByID(target))
				if (!clearCircle(*t->getPosition())) return FALSE;
			for (ObjectID id:crew)
				if (const Object *r=TheGameLogic->findObjectByID(id))
					if (!r->isEffectivelyDead() && !r->isContained() && r->getControllingPlayer()==m_player &&
					    !clearCircle(*r->getPosition())) return FALSE;
			return TRUE;
		};
		if (previousBlastActive(vehicle) && !clearGroup(m_demoPreviousCrew,m_demoPreviousTarget)) return FALSE;
		if (vehicle->getID()==m_demoRaidRide && m_demoRaidStart && now-m_demoRaidStart<25u*second &&
		    (!releasedBlastRoute || m_demoRaidReleased) &&
		    !clearGroup(m_demoRaidCrew,m_demoRaidTarget)) return FALSE;
		return TRUE;
	};
	// Validate the route the vehicle can actually traverse, including bends around terrain.
	auto safePath = [&](Object *vehicle, const Coord3D &from, const Coord3D &to, Real *length = nullptr, const Coord3D *blast = nullptr) -> Bool {
		auto clearLeg = [&](const Coord3D &a, const Coord3D &b) -> Bool {
			if (wingDist(a,b)>sqr(1.0f) && !raidBlastLeg(vehicle,a,b)) return FALSE;
			if (!blast) return TRUE;
			const Real dx = b.x-a.x, dy=b.y-a.y, lenSq=dx*dx+dy*dy;
			const Real t=lenSq>0 ? max(0.0f,min(1.0f,((blast->x-a.x)*dx+(blast->y-a.y)*dy)/lenSq)) : 0.0f;
			const Real limit=max(0.0f,min(350.0f,WWMath::Sqrtf(wingDist(from,*blast)))-25.0f);
			return sqr(a.x+t*dx-blast->x)+sqr(a.y+t*dy-blast->y)>=sqr(limit);
		};
		const auto &loco = vehicle->getAI()->getLocomotorSet();
		if (!TheAI->pathfinder()->clientSafeQuickDoesPathExist(loco, &from, &to))
		{
			if (fast && TheGlobalData->m_aiTrace) printf("GX_RAID_PATH_CHECK %u %d %d 0 0 0\n", now, me, int(vehicle->getID()));
			return FALSE;
		}
		if (!fast)
		{
			if (length) *length = WWMath::Sqrtf(wingDist(from, to));
			return safeLeg(from, to);
		}
		Path *path = TheAI->pathfinder()->findGroundPath(&from, &to, 2, FALSE);
		Bool safe = path && path->getLastNode() && wingDist(*path->getLastNode()->getPosition(), to) < sqr(120.0f);
		Coord3D at = from;
		Real distance = 0.0f;
		Int nodes = 0;
		if (path)
		{
			for (PathNode *n = path->getFirstNode(); n; n = n->getNextOptimized())
			{
				const Coord3D next = *n->getPosition();
				safe = safe && safeLeg(at, next) && clearLeg(at,next);
				distance += WWMath::Sqrtf(wingDist(at, next));
				at = next;
				++nodes;
			}
			deleteInstance(path);
		}
		safe = safe && safeLeg(at, to) && clearLeg(at,to);
		distance += WWMath::Sqrtf(wingDist(at, to));
		if (length) *length = distance;
		if (TheGlobalData->m_aiTrace)
			printf("GX_RAID_PATH_CHECK %u %d %d %d %d %.0f\n", now, me, int(vehicle->getID()), int(safe), nodes, distance);
		return safe;
	};
	// The preferred site may be on a cliff, in a building footprint, or
	// across water. Find a genuinely reachable nearby approach before
	// deciding between direct and flank routes. Never dismount far from prey.
	auto reachableDrop = [&](Object *v, Coord3D *drop, Bool prey) -> Bool {
		if (!fast) return TRUE;
		const Coord3D from = *v->getPosition(), wanted = *drop;
		const auto &loco = v->getAI()->getLocomotorSet();
		if (TheAI->pathfinder()->clientSafeQuickDoesPathExist(loco, &from, drop)) return TRUE;
		Region3D extent; TheTerrainLogic->getExtent(&extent);
		for (Real radius : {100.0f, 160.0f, 250.0f, 400.0f})
		{
			if (prey && radius > 160.0f) break;
			Bool found = FALSE;
			Real best = 1.0e9f;
			for (Int i = 0; i < 8; ++i)
			{
				const Real angle = 2.0f * PI * i / 8.0f;
				Coord3D p = {wanted.x + radius * Cos(angle), wanted.y + radius * Sin(angle), 0.0f};
				if (p.x < extent.lo.x + 50 || p.y < extent.lo.y + 50 || p.x > extent.hi.x - 50 || p.y > extent.hi.y - 50) continue;
				p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
				Real length = 0;
				if (!safePath(v, from, p, &length)) continue;
				if (length < best) { found = TRUE; best = length; *drop = p; }
			}
			if (found)
			{
				if (TheGlobalData->m_aiTrace) printf("GX_RAID_ADJUST %u %d %d %.0f %.0f %.0f %.0f\n", now, me, int(v->getID()), wanted.x, wanted.y, drop->x, drop->y);
				return TRUE;
			}
		}
		return FALSE;
	};
	auto safeMove = [&](Object *vehicle, const Coord3D &drop) {
		if (!safeRaids) { routeMove(vehicle, drop); return TRUE; }
		const Coord3D from = *vehicle->getPosition();
		Coord3D waypoint;
		if (safePath(vehicle, from, drop))
			waypoint = drop;
		else if (!detourWaypoint(vehicle, drop, FALSE, &waypoint) || (fast ? (!safePath(vehicle, from, waypoint) || !safePath(vehicle, waypoint, drop)) : (!safeLeg(from, waypoint) || !safeLeg(waypoint, drop))))
			return FALSE;
		vehicle->getAI()->aiMoveToPosition(&waypoint, CMD_FROM_AI);
		return TRUE;
	};
	auto abortRaid = [&](Object *vehicle) {
		const Coord3D from = *vehicle->getPosition();
		if ((hijackRetreat || (compactLock && vehicle->getID()==m_compactRaidRide) || (splitDemo && vehicle->getID()==m_demoContinueRide)) && m_raidAbortRide == INVALID_ID && vehicle->getContain()->getContainCount() > 0 &&
		    wingDist(from,m_baseCenter) > sqr(450.0f))
		{
			m_raidAbortRide=vehicle->getID();
			m_raidAbortUntil=now+90u*second;
			if (TheGlobalData->m_aiTrace)
				printf("GX_RAID_ABORT_RESERVED %u %d %d\n",now,me,int(m_raidAbortRide));
		}
		const Bool returning = safeMove(vehicle, m_baseCenter);
		if (!returning)
		{
			Coord3D escape;
			if (fallbackPoint(vehicle, m_baseCenter, &escape) && (fast ? safePath(vehicle, from, escape) : safeLeg(from, escape)))
				vehicle->getAI()->aiMoveToPosition(&escape, CMD_FROM_AI);
			else if (escapeFlanks)
			{
				// The direct retreat and the influence-map retreat may both
				// be cut off. Search short reachable escape legs, including
				// sideways routes. Do not sit under a gun if one exists.
				Region3D bounds; TheTerrainLogic->getExtent(&bounds);
				Bool found = FALSE;
				Real best = 1.0e9f;
				for (Real radius : {250.0f, 450.0f, 650.0f})
					for (Int i = 0; i < 12; ++i)
					{
						const Real angle = 2.0f * PI * i / 12.0f;
						Coord3D p = {from.x + radius * Cos(angle), from.y + radius * Sin(angle), 0.0f};
						if (p.x < bounds.lo.x + 50 || p.y < bounds.lo.y + 50 || p.x > bounds.hi.x - 50 || p.y > bounds.hi.y - 50) continue;
						p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
						if (!safePath(vehicle, from, p)) continue;
						const Real score = threatAlong(from, p, FALSE) * 1000.0f + WWMath::Sqrtf(wingDist(p, m_baseCenter)) + radius;
						if (score < best) { escape = p; best = score; found = TRUE; }
					}
				// A gun can become visible after the raid is already within its
				// range. If all completely safe legs fail, do not sit still.
				// Choose a traversable exit that reduces exposure, allowing
				// a bend inside a circle already entered, never a new circle.
				if (fast && !found)
				{
					Bool exposed = FALSE;
					for (const Defense &d : defenses) exposed |= wingDist(from, d.pos) < sqr(d.radius);
					if (exposed)
					{
						const auto &loco = vehicle->getAI()->getLocomotorSet();
						for (Real radius : {250.0f, 450.0f, 650.0f})
							for (Int i = 0; i < 12; ++i)
							{
								const Real angle = 2.0f * PI * i / 12.0f;
								Coord3D p = {from.x + radius * Cos(angle), from.y + radius * Sin(angle), 0};
								if (p.x < bounds.lo.x + 50 || p.y < bounds.lo.y + 50 || p.x > bounds.hi.x - 50 || p.y > bounds.hi.y - 50) continue;
								p.z = TheTerrainLogic->getGroundHeight(p.x,p.y);
								Bool outward = TRUE;
								for (const Defense &d : defenses)
									if (wingDist(from,d.pos) < sqr(d.radius) && wingDist(p,d.pos) <= wingDist(from,d.pos)) { outward = FALSE; break; }
								if (!outward || !TheAI->pathfinder()->clientSafeQuickDoesPathExist(loco,&from,&p)) continue;
								Path *path = TheAI->pathfinder()->findGroundPath(&from,&p,2,FALSE);
								if (!path) continue;
								Bool valid = path->getLastNode() && wingDist(*path->getLastNode()->getPosition(), p) < sqr(120.0f);
								Real cost = 0;
								Coord3D at = from;
								for (PathNode *n = path->getFirstNode(); n && valid; n = n->getNextOptimized())
								{
									const Coord3D next = *n->getPosition();
									const Real length = WWMath::Sqrtf(wingDist(at,next));
									cost += length;
									const Int steps = max(1, Int(length / 50.0f));
									for (Int step = 1; step <= steps && valid; ++step)
									{
										const Coord3D sample = {at.x + (next.x-at.x)*step/steps, at.y + (next.y-at.y)*step/steps, 0};
										for (const Defense &d : defenses)
										{
											const Real dist = WWMath::Sqrtf(wingDist(sample,d.pos));
											if (dist >= d.radius) continue;
											if (wingDist(from,d.pos) >= sqr(d.radius)) { valid = FALSE; break; }
											cost += (length / steps) * (2.0f + (d.radius-dist)/d.radius);
										}
									}
									at = next;
								}
								deleteInstance(path);
								if (valid && cost < best) { found = TRUE; best = cost; escape = p; }
							}
						if (found && TheGlobalData->m_aiTrace)
							printf("GX_RAID_EMERGENCY_EXIT %u %d %d %.0f %.0f %.0f\n",now,me,int(vehicle->getID()),escape.x,escape.y,best);
					}
				}
				if (found)
				{
					if (!fast || !vehicle->getAI()->isMoving() || !vehicle->getAI()->getGoalPosition() ||
					    wingDist(*vehicle->getAI()->getGoalPosition(),escape) > sqr(100.0f))
						vehicle->getAI()->aiMoveToPosition(&escape, CMD_FROM_AI);
					if (TheGlobalData->m_aiTrace) printf("GX_RAID_ESCAPE %u %d %d %.0f %.0f\n", now, me, int(vehicle->getID()), escape.x, escape.y);
				}
				else vehicle->getAI()->aiIdle(CMD_FROM_AI);
			}
			else vehicle->getAI()->aiIdle(CMD_FROM_AI);
		}
		if (TheGlobalData->m_aiTrace)
			printf("GX_RAID_SAFE_ABORT %u %d %d %d\n", now, me, int(vehicle->getID()), int(returning));
	};

	// GeneralsX @feature Codex 21/12/2026 Preflight an outward route before
	// unloading. Include actual terrain bends; merely selecting a distant
	// endpoint can send the Technical back across the bombers' target.
	auto chooseBlastExit = [&](Object *car, const Coord3D &from, const Coord3D &blast, Coord3D *exit) {
		Region3D bounds; TheTerrainLogic->getExtent(&bounds);
		Real best=1.0e9f;
		for (Real radius : {320.0f,480.0f})
			for (Int j=0;j<12;++j)
			{
				const Real angle=2.0f*PI*j/12.0f;
				Coord3D p={from.x+radius*Cos(angle),from.y+radius*Sin(angle),0};
				if (p.x<bounds.lo.x+65 || p.y<bounds.lo.y+65 || p.x>bounds.hi.x-65 || p.y>bounds.hi.y-65 ||
				    wingDist(p,blast)<sqr(410.0f)) continue;
				p.z=TheTerrainLogic->getGroundHeight(p.x,p.y);
				Real length=0;
				if (!safePath(car,from,p,&length,&blast) || length>radius*1.4f) continue;
				const Real score=length+0.25f*WWMath::Sqrtf(wingDist(p,m_baseCenter));
				if (score<best) { best=score; *exit=p; }
			}
		return best<1.0e9f;
	};
	// GeneralsX @feature Codex 21/12/2026 Choose an economic objective and a
	// reachable approach together. A blocked supply pile is not a reason to
	// keep driving into its defenses. Recon points are on the OUTSIDE of the
	// enemy base. Prefer never-seen points, but initially fogged terrain is
	// common; also allow fogged approaches outside the vehicle's vision.
	struct RaidSite { Coord3D point; Object *target; Real score; };
	auto selectRaidSite = [&](Object *vehicle, Bool scout, RaidSite *site) {
		const Coord3D from = *vehicle->getPosition();
		const Int aboard = vehicle->getContain()->getContainCount();
		Region3D bounds; TheTerrainLogic->getExtent(&bounds);
		std::vector<RaidSite> candidates;
		auto add = [&](Coord3D p, Object *target, Real value) {
			if (p.x < bounds.lo.x + 65 || p.y < bounds.lo.y + 65 ||
			    p.x > bounds.hi.x - 65 || p.y > bounds.hi.y - 65) return;
			for (const Defense &d : defenses)
				if (wingDist(p, d.pos) < sqr(d.radius)) return;
			p.z = TheTerrainLogic->getGroundHeight(p.x,p.y);
			if (!target)
			{
				const CellShroudStatus seen=ThePartitionManager->getShroudStatusForPlayer(me,&p);
				if (seen==CELLSHROUD_CLEAR || wingDist(from,p)<sqr(max(220.0f,vehicle->getVisionRange()*0.8f))) return;
				if (seen==CELLSHROUD_SHROUDED) value+=160.0f;
			}
			const Real cost = WWMath::Sqrtf(wingDist(from,p)) - value;
			candidates.push_back({p,target,cost});
		};
		for (Object *e = TheGameLogic->getFirstObject(); e; e = e->getNextObject())
		{
			if (e->isEffectivelyDead() || m_player->getRelationship(e->getTeam()) != ENEMIES ||
			    !maverickKnowsAbout(e,me) || e->isAirborneTarget() || isRaidDefense(e)) continue;
			Real value = 0;
			if (opening == OPENING_DEMOLITION_RUSH)
			{
				if (!e->isKindOf(KINDOF_STRUCTURE) || !demolitionRank(e) || terroristsNeeded(e) > aboard ||
				    (splitDemo && e->getID()==m_demoPreviousTarget && now<m_demoPreviousUntil)) continue;
				value = 2000.0f + 150.0f * demolitionRank(e);
			}
			else
			{
				if (e->isKindOf(KINDOF_VEHICLE) && e->isKindOf(KINDOF_HARVESTER)) value = 2400.0f;
				else if (e->isKindOf(KINDOF_DOZER)) value = muster && opening == OPENING_HIJACK_RUSH ? 3300.0f : 2300.0f;
				else if (TheGameLogic->followsAIRules(AI_RULES_HIJACK_TARGET_VALUE) && opening==OPENING_HIJACK_RUSH &&
				    e->isKindOf(KINDOF_VEHICLE) && e->isKindOf(KINDOF_CAN_ATTACK) && usefulHijackVehicle(e)) value=2000.0f;
				else if (e->isKindOf(KINDOF_FS_SUPPLY_CENTER) || e->isKindOf(KINDOF_FS_POWER)) value = 1800.0f;
				if (!value) continue;
			}
			if (TheGameLogic->isNoRushProtected(e,m_player)) continue;
			const Coord3D t = *e->getPosition();
			if (!scout && wingDist(from,t) > sqr(440.0f)) continue;
			const Real offset = opening == OPENING_DEMOLITION_RUSH ? (handoff ? 230.0f : 110.0f) : 205.0f;
			add(maverickComputeOffsetToward(t,from,offset),e,value);
			for (Int i = 0; i < 8; ++i)
			{
				const Real a = 2.0f * PI * i / 8.0f;
				add({t.x + offset * Cos(a), t.y + offset * Sin(a), 0},e,value);
			}
		}
		if (scout)
		{
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				Player *p = ThePlayerList->getNthPlayer(i);
				Coord3D base;
				if (!p || p == m_player || !p->isPlayerActive() || !p->isPlayableSide() ||
				    m_player->getRelationship(p->getDefaultTeam()) != ENEMIES ||
				    (opening != OPENING_DEMOLITION_RUSH && !dozerArmy(p)) ||
				    !maverickStartPositionLoc(p->getMpStartIndex(),&base)) continue;
				// Look into the base from its edge, not from the center of a supply pile.
				for (Real radius : {720.0f, 520.0f, 340.0f})
					for (Int j = 0; j < 12; ++j)
					{
						const Real a = 2.0f * PI * j / 12.0f;
						Real bonus=(720.0f-radius)*0.6f;
					if (compactDemo)
					{
						const Real dx=base.x-m_baseCenter.x,dy=base.y-m_baseCenter.y;
						const Real len=max(1.0f,WWMath::Sqrtf(dx*dx+dy*dy));
						const Real side=WWMath::Fabs((dx*Sin(a)-dy*Cos(a))/len);
						const Real behind=max(0.0f,(dx*Cos(a)+dy*Sin(a))/len);
						bonus+=420.0f*side+180.0f*behind;
					}
					add({base.x+radius*Cos(a),base.y+radius*Sin(a),0},nullptr,bonus);
					}
				for (Object *e = TheGameLogic->getFirstObject(); e; e = e->getNextObject())
					if (!e->isEffectivelyDead() && e->isKindOf(KINDOF_SUPPLY_SOURCE) && wingDist(*e->getPosition(),base)<sqr(1000.0f))
					{
						const Coord3D t = *e->getPosition();
						for (Int j=0;j<8;++j)
						{
							const Real a=2.0f*PI*j/8.0f;
							add({t.x+360.0f*Cos(a),t.y+360.0f*Sin(a),0},nullptr,180.0f);
						}
					}
			}
		}
		std::stable_sort(candidates.begin(),candidates.end(),[](const RaidSite &a,const RaidSite &b){return a.score<b.score;});
		Bool found=FALSE;
		Real best=1.0e9f;
		for (const RaidSite &c : candidates)
		{
			// Euclidean distance is a lower bound; avoid expensive path tests
			// once the remaining alternatives cannot improve the selected route.
			if (found && c.score >= best) break;
			Real length=0;
			if (!safePath(vehicle,from,c.point,&length)) continue;
			if (c.target)
			{
				// The dismount-to-target leg must also stay clear of defenses
				// and be traversable by an actual passenger, not just the car.
				const Coord3D approach=maverickComputeOffsetToward(*c.target->getPosition(),c.point,55.0f);
				if (!safeLeg(c.point,approach)) continue;
				Bool canWalk=FALSE;
				for (Object *r=TheGameLogic->getFirstObject();r;r=r->getNextObject())
					if (r->getContainedBy()==vehicle && r->getAI() &&
					    TheAI->pathfinder()->clientSafeQuickDoesPathExist(r->getAI()->getLocomotorSet(),&c.point,&approach))
					{ canWalk=TRUE; break; }
				if (!canWalk) continue;
				if (handoff && opening==OPENING_DEMOLITION_RUSH && wingDist(from,c.point)<sqr(450.0f))
				{
					Coord3D exit;
					if (!chooseBlastExit(vehicle,c.point,*c.target->getPosition(),&exit)) continue;
				}
			}
			const Real cost=c.score+length-WWMath::Sqrtf(wingDist(from,c.point));
			if (cost<best) { best=cost; *site=c; found=TRUE; }
		}
		if (!found && scout && wingDist(from,m_baseCenter)<homeSqr)
		{
			Coord3D fallback; Bool prey=FALSE,searching=FALSE;
			if (raidDropPoint(opening,from,&fallback,&prey,&searching) && !prey &&
			    reachableDrop(vehicle,&fallback,FALSE) && safePath(vehicle,from,fallback))
			{ *site={fallback,nullptr,0}; best=WWMath::Sqrtf(wingDist(from,fallback)); found=TRUE; }
		}
		if (found && TheGlobalData->m_aiTrace)
			printf("GX_RAID_SITE %u %d %d %d %.0f %.0f %.0f %d\n",now,me,int(vehicle->getID()),site->target?int(site->target->getID()):0,site->point.x,site->point.y,best,int(candidates.size()));
		if (!found && scout && TheGlobalData->m_aiTrace)
			printf("GX_RAID_NO_SITE %u %d %d %d %.0f %.0f\n",now,me,int(vehicle->getID()),int(candidates.size()),from.x,from.y);
		return found;
	};
	// GeneralsX @feature Codex 21/12/2026 Rule 197 only: the fully loaded
	// Technicals use the active dispatch loop, not the waiting transport branch.
	// Search both sides and multiple lateral offsets; respect actual path
	// connectivity (especially the water and ramps on Tournament Island).
	auto tryFlank = [&](Object *vehicle, const Coord3D &drop) {
		if (!testFlanks || now > lastLaunch * second)
			return FALSE;
		Int opponents = 0;
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (p != m_player && p->isPlayableSide() && p->isPlayerActive() &&
			    m_player->getRelationship(p->getDefaultTeam()) == ENEMIES) ++opponents;
		}
		const Coord3D from = *vehicle->getPosition();
		const Real length = WWMath::Sqrtf(wingDist(from, drop));
		if (opponents != 1 || length <= (compactDemo ? 420.0f : 1100.0f))
		{
			if (TheGlobalData->m_aiTrace)
				printf("GX_RAID_FLANK_CHECK %u %d %d %.0f 0 -1 -1\n", now, me, int(vehicle->getID()), length);
			return FALSE;
		}
		Region3D extent;
		TheTerrainLogic->getExtent(&extent);
		const Real dx = (drop.x - from.x) / length, dy = (drop.y - from.y) / length;
		const Int preferred = openingStyle(m_player) == 1 ? -1 : 1;
		const Real direct = threatAlong(from, drop, FALSE);
		Bool found = FALSE;
		Coord3D best = {};
		Real bestThreat = 0, bestLength = 0;
		for (Int side : {preferred, -preferred})
			for (Real along : {0.45f, 0.65f})
				for (Real lateral : {0.22f, 0.35f, 0.45f})
				{
					const Real offset = min(800.0f, length * lateral);
					Coord3D flank = {from.x + dx * length * along - dy * side * offset,
					                 from.y + dy * length * along + dx * side * offset, 0.0f};
					if (flank.x <= extent.lo.x + 100.0f || flank.y <= extent.lo.y + 100.0f ||
					    flank.x >= extent.hi.x - 100.0f || flank.y >= extent.hi.y - 100.0f) continue;
					flank.z = TheTerrainLogic->getGroundHeight(flank.x, flank.y);
					Real firstLength = 0, secondLength = 0;
					if (!safePath(vehicle, from, flank, &firstLength) || !safePath(vehicle, flank, drop, &secondLength)) continue;
					const Real threat = threatAlong(from, flank, FALSE) + threatAlong(flank, drop, FALSE);
					const Real detour = firstLength + secondLength;
					if (!found || threat < bestThreat || (threat == bestThreat && detour < bestLength))
					{
						found = TRUE; best = flank; bestThreat = threat; bestLength = detour;
					}
				}
		const Bool selected = found && bestThreat <= direct;
		if (TheGlobalData->m_aiTrace)
			printf("GX_RAID_FLANK_CHECK %u %d %d %.0f %d %.1f %.1f %d\n", now, me, int(vehicle->getID()),
			       length, int(selected), bestThreat, direct, int(found));
		if (!selected) return FALSE;
		vehicle->getAI()->aiMoveToPosition(&best, CMD_FROM_AI);
		if (TheGlobalData->m_aiTrace)
			printf("GX_RAID_FLANK %u %d %d %.0f %.0f\n", now, me, int(vehicle->getID()), best.x, best.y);
		return TRUE;
	};

	// Coordinate the actual landed crew and its own transport. The old
	// empty-car heuristic incorrectly commandeered unrelated Technicals.
	if (handoff && m_demoRaidStart)
	{
		const UnsignedInt elapsed=now-m_demoRaidStart;
		Object *car=TheGameLogic->findObjectByID(m_demoRaidRide);
		Object *target=TheGameLogic->findObjectByID(m_demoRaidTarget);
		if (!car || car->isEffectivelyDead() || car->getControllingPlayer()!=m_player || elapsed>=90u*second)
		{
			m_demoRaidRide=INVALID_ID;
			car=nullptr;
		}
		if (!target || target->isEffectivelyDead() || m_player->getRelationship(target->getTeam())!=ENEMIES || elapsed>=(clearance?25u:15u)*second)
		{
			m_demoRaidTarget=INVALID_ID;
			target=nullptr;
		}
		Bool clear= !car;
		if (car && car->getAI())
		{
			const Coord3D from=*car->getPosition();
			AIUpdateInterface *ai=car->getAI();
			const Bool unloaded=car->getContain()->getContainCount()==0;
			Bool delivered=unloaded;
			if (splitDemo && m_demoContinueRide==car->getID())
			{
				delivered=TRUE;
				for (ObjectID id:m_demoRaidCrew)
					if (Object *r=TheGameLogic->findObjectByID(id))
						if (r->getContainedBy()==car) delivered=FALSE;
				// Exit through the normal containment state. If blocked,
				// safely fall back to complete evacuation.
				if (!delivered && elapsed>=6u*second)
				{
					m_demoContinueRide=INVALID_ID;
					for (Object *r=TheGameLogic->getFirstObject();r;r=r->getNextObject())
						if (r->getContainedBy()==car && named(r,"InfantryTerrorist") &&
						    std::find(std::begin(m_demoRaidCrew),std::end(m_demoRaidCrew),r->getID())==std::end(m_demoRaidCrew))
							for (ObjectID &slot:m_demoRaidCrew) if (slot==INVALID_ID) {slot=r->getID();break;}
					ai->aiEvacuate(FALSE,CMD_FROM_AI);
					if (TheGlobalData->m_aiTrace) printf("GX_RAID_SPLIT_FALLBACK %u %d %d\n",now,me,int(car->getID()));
				}
			}
			clear=delivered && wingDist(from,m_demoRaidDrop)>sqr(260.0f);
			if (target) clear=clear && wingDist(from,*target->getPosition())>sqr(holdFire?400.0f:325.0f);
			if (TheGlobalData->m_aiTrace)
				printf("GX_RAID_HANDOFF_STATE %u %d %d %d %.0f %.0f %d %d %d\n",now,me,int(car->getID()),int(m_demoRaidTarget),from.x,from.y,int(unloaded),int(clear),int(m_demoRaidReleased));
			if (delivered)
			{
				const Bool partial=splitDemo && !unloaded && m_demoContinueRide==car->getID();
				if (partial && clear && m_demoRaidReleased)
				{
					m_demoPreviousTarget=m_demoRaidTarget;
					m_demoPreviousUntil=now+20u*second;
					std::copy(std::begin(m_demoRaidCrew),std::end(m_demoRaidCrew),std::begin(m_demoPreviousCrew));
					m_demoRaidRide=INVALID_ID;
					if (TheGlobalData->m_aiTrace)
						printf("GX_RAID_SPLIT_CONTINUE %u %d %d %d %d\n",now,me,int(car->getID()),int(m_demoPreviousTarget),car->getContain()->getContainCount());
				}
				else if ((!splitDemo || (clear && !partial)) && wingDist(from,m_baseCenter)<homeSqr)
				{
					if (TheGlobalData->m_aiTrace) printf("GX_RAID_HOME %u %d %d %u\n",now,me,int(car->getID()),elapsed);
					m_demoRaidRide=INVALID_ID;
				}
				else if (!clear && elapsed<(clearance?22u:12u)*second)
				{
					// Preserve the planned escape only while it is still safe.
					const Coord3D blast=target?*target->getPosition():m_demoRaidDrop;
					if (!ai->isMoving() || !ai->getGoalPosition() || wingDist(*ai->getGoalPosition(),m_demoRaidExit)>sqr(90.0f) ||
					    !safeLeg(from,m_demoRaidExit))
					{
						if (!safePath(car,from,m_demoRaidExit,nullptr,&blast))
						{
							Coord3D alternative;
							if (chooseBlastExit(car,from,blast,&alternative)) m_demoRaidExit=alternative;
						}
						if (safePath(car,from,m_demoRaidExit,nullptr,&blast))
							ai->aiMoveToPosition(&m_demoRaidExit,CMD_FROM_AI);
						else abortRaid(car);
					}
				}
				else
				{
					if (partial) { if (ai->isMoving()) ai->aiIdle(CMD_FROM_AI); }
					else if (splitDemo && clear && elapsed<60u*second &&
					    car->getBodyModule() && car->getBodyModule()->getHealth()>=0.65f*car->getBodyModule()->getMaxHealth())
					{
						// Empty post-delivery car: pick reachable visible
						// salvage before isolated supply trucks.
						Object *crate=nullptr, *truck=nullptr;
						Real crateCost=sqr(500.0f), truckCost=sqr(900.0f);
						for (Object *e=TheGameLogic->getFirstObject();e;e=e->getNextObject())
						{
							const Coord3D p=*e->getPosition();
							const Real d=wingDist(from,p);
							if (elapsed<16u*second && wingDist(p,target?*target->getPosition():m_demoRaidDrop)<sqr(410.0f)) continue;
							if (!e->isDestroyed() && named(e,"SalvageCrate") &&
							    !car->testWeaponSetFlag(WEAPONSET_CRATEUPGRADE_TWO) && d<crateCost &&
							    ThePartitionManager->getShroudStatusForPlayer(me,&p)==CELLSHROUD_CLEAR &&
							    safePath(car,from,p))
							{ crate=e;crateCost=d; }
							if (e->isEffectivelyDead() || !e->isKindOf(KINDOF_HARVESTER) || !e->isKindOf(KINDOF_VEHICLE) ||
							    e->isKindOf(KINDOF_AIRCRAFT) || e->isAirborneTarget() || d>=truckCost ||
							    m_player->getRelationship(e->getTeam())!=ENEMIES || !maverickKnowsAbout(e,me) ||
							    TheGameLogic->isNoRushProtected(e,m_player)) continue;
							const Real reach=max(70.0f,maverickTemplateMaxWeaponRange(car->getTemplate())*0.8f);
							const Coord3D approach=maverickComputeOffsetToward(p,from,reach);
							if (!safeLeg(approach,p) || !safePath(car,from,approach)) continue;
							truck=e;truckCost=d;
						}
						if (crate)
						{
							const Coord3D p=*crate->getPosition();
							if (!ai->isMoving() || !ai->getGoalPosition() || wingDist(*ai->getGoalPosition(),p)>sqr(35.0f))
							{
								ai->aiMoveToPosition(&p,CMD_FROM_AI);
								if (TheGlobalData->m_aiTrace) printf("GX_DEMO_SALVAGE %u %d %d %d\n",now,me,int(car->getID()),int(crate->getID()));
							}
						}
						else if (truck)
						{
							const Real reach=max(70.0f,maverickTemplateMaxWeaponRange(car->getTemplate())*0.8f);
							if (clearance && wingDist(from,*truck->getPosition())>sqr(reach))
							{
								const Coord3D approach=maverickComputeOffsetToward(*truck->getPosition(),from,reach);
								if (!ai->isMoving() || !ai->getGoalPosition() || wingDist(*ai->getGoalPosition(),approach)>sqr(60.0f))
									safeMove(car,approach);
							}
							else if (ai->getGoalObject()!=truck)
							{
								ai->aiAttackObject(truck,NO_MAX_SHOTS_LIMIT,CMD_FROM_AI);
								if (TheGlobalData->m_aiTrace) printf("GX_DEMO_HARASS %u %d %d %d\n",now,me,int(car->getID()),int(truck->getID()));
							}
						}
						else if (!safeMove(car,m_baseCenter)) abortRaid(car);
					}
					else
					{
					const Coord3D *goal=ai->getGoalPosition();
					if (!ai->isMoving() || !goal || wingDist(*goal,m_baseCenter)>=wingDist(from,m_baseCenter) ||
					    !safeLeg(from,*goal))
						if (!safeMove(car,m_baseCenter)) abortRaid(car);
					}
				}
			}
		}
		if (target && !m_demoRaidReleased)
		{
			// Crew walks toward a waiting point until the car clears, then
			// gets one explicit objective. Do not delay indefinitely if
			// the car is stuck or destroyed.
			if (clear || (!holdFire && elapsed>=(clearance?20u:splitDemo && m_demoContinueRide!=INVALID_ID?8u:4u)*second))
			{
				m_demoRaidReleased=TRUE;
				if (TheGlobalData->m_aiTrace)
					printf("GX_RAID_HANDOFF_RELEASE %u %d %d %d %u %d\n",now,me,int(m_demoRaidRide),int(m_demoRaidTarget),elapsed,int(clear));
			}
			else
			{
				Coord3D wait=maverickComputeOffsetToward(*target->getPosition(),m_demoRaidDrop,135.0f);
				wait.z=TheTerrainLogic->getGroundHeight(wait.x,wait.y);
				for (ObjectID id:m_demoRaidCrew)
				{
					Object *r=TheGameLogic->findObjectByID(id);
					if (!r || r->isEffectivelyDead() || r->isContained() || !r->getAI()) continue;
					if (holdFire)
					{
						if (!r->getAI()->isIdle()) r->getAI()->aiIdle(CMD_FROM_AI);
						continue;
					}
					if (wingDist(*r->getPosition(),wait)>sqr(25.0f) && safeLeg(*r->getPosition(),wait) &&
					    (!r->getAI()->isMoving() || !r->getAI()->getGoalPosition() || wingDist(*r->getAI()->getGoalPosition(),wait)>sqr(60.0f)))
						r->getAI()->aiMoveToPosition(&wait,CMD_FROM_AI);
				}
			}
		}
		if (target && m_demoRaidReleased)
			for (ObjectID id:m_demoRaidCrew)
			{
				Object *r=TheGameLogic->findObjectByID(id);
				if (!r || r->isEffectivelyDead() || r->isContained() || !r->getAI() ||
				    r->getAI()->getGoalObject()==target) continue;
				const Coord3D approach=maverickComputeOffsetToward(*target->getPosition(),*r->getPosition(),55.0f);
				if (safeLeg(*r->getPosition(),approach) &&
				    TheAI->pathfinder()->clientSafeQuickDoesPathExist(r->getAI()->getLocomotorSet(),r->getPosition(),&approach))
					r->getAI()->aiAttackObject(target,NO_MAX_SHOTS_LIMIT,CMD_FROM_AI);
			}
		if (m_demoRaidRide==INVALID_ID && m_demoRaidTarget==INVALID_ID) m_demoRaidStart=0;
		if (splitDemo && m_demoContinueRide!=INVALID_ID)
		{
			Object *continuing=TheGameLogic->findObjectByID(m_demoContinueRide);
			if (!continuing || continuing->isEffectivelyDead() || continuing->getControllingPlayer()!=m_player ||
			    continuing->getContain()->getContainCount()==0) m_demoContinueRide=INVALID_ID;
		}
	}

	// An aborted Hijacker raid remains a transport, not a generic combat
	// vehicle. Crossing the broad home radius is not sufficient; return
	// to the vicinity of the actual base before handing the crew back.
	if (retreatReserved && m_raidAbortRide != INVALID_ID)
	{
		Object *car=TheGameLogic->findObjectByID(m_raidAbortRide);
		if (!car || car->isEffectivelyDead() || car->getControllingPlayer()!=m_player ||
		    now>=m_raidAbortUntil || !car->getAI())
			m_raidAbortRide=INVALID_ID;
		else
		{
			const Coord3D from=*car->getPosition();
			AIUpdateInterface *ai=car->getAI();
			if (wingDist(from,m_baseCenter)<sqr(450.0f))
			{
				if (car->getContain()->getContainCount()>0)
				{
					// Evacuation is asynchronous. Keep this car reserved until
					// containment is actually empty, not merely until ordered.
					if (ai->isIdle() || (now+13*me)%(3*second)==0) ai->aiEvacuate(FALSE,CMD_FROM_AI);
					return;
				}
				if (TheGlobalData->m_aiTrace)
					printf("GX_RAID_ABORT_HOME %u %d %d\n",now,me,int(m_raidAbortRide));
				if (validated && m_compactRaidRide==m_raidAbortRide) m_compactRaidRide=INVALID_ID;
				if (splitDemo && m_demoContinueRide==m_raidAbortRide) m_demoContinueRide=INVALID_ID;
				m_raidAbortRide=INVALID_ID;
				return;
			}
			const Coord3D *goal=ai->getGoalPosition();
			if (!ai->isMoving() || !goal || !safeLeg(from,*goal))
				abortRaid(car);
		}
	}
	// The Technicals of our own team: one waiting at home to fill, raids out.
	Object *ride = nullptr;
	Int riding = 0;
	Bool raidOut = (handoff && m_demoRaidRide!=INVALID_ID) || (retreatReserved && m_raidAbortRide!=INVALID_ID);
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getTeam() != own || o->isEffectivelyDead() || !o->getAI() || !isTechnical(o) ||
		    (handoff && o->getID()==m_demoRaidRide) || (retreatReserved && o->getID()==m_raidAbortRide))
			continue;
		const Bool home = wingDist(*o->getPosition(), m_baseCenter) < homeSqr;
		const Int aboard = o->getContain()->getContainCount();
		AIUpdateInterface *ai = o->getAI();
		if (home && aboard > 0 && ai->isIdle() && now > lastLaunch * second)
		{
			// The openings are over: whoever rode home gets out and rejoins the army.
			ai->aiEvacuate(FALSE, CMD_FROM_AI);
			continue;
		}
		const Bool departing = (splitDemo && aboard>0 && o->getID()==m_demoContinueRide) ||
		    (compactLock && aboard>0 && o->getID()==m_compactRaidRide) ||
		    (fast && aboard >= wantHijackers + wantRockets + wantTerrorists && ai->isMoving() &&
		     ai->getGoalPosition() && wingDist(*ai->getGoalPosition(), m_baseCenter) >= homeSqr);
		if (home && aboard < o->getContain()->getContainMax() && (fast ? !departing : !(aboard > 0 && ai->isMoving())))
		{
			// A badly damaged car would only carry its crew to their deaths.
			const BodyModuleInterface *body = o->getBodyModule();
			if (hitMemory && body && body->getHealth() < 0.6f * body->getMaxHealth())
			{
				if (aboard > 0 && ai->isIdle())
				{
					ai->aiEvacuate(FALSE, CMD_FROM_AI);
					if (TheGlobalData->m_aiTrace) printf("GX_RAID_DAMAGED_HOME %u %d %d %d\n", now, me, int(o->getID()), aboard);
				}
				continue;
			}
			if (!ride || aboard > riding)
			{
				ride = o;
				riding = aboard;
			}
			continue;
		}
		if (aboard == 0)
		{
			// Terrorists' detonation damages their own Technical. Leave the
			// blast area as soon as all passengers are off, even if the empty
			// vehicle has acquired an enemy to shoot at.
			if (withdrawal && !handoff && !home && opening==OPENING_DEMOLITION_RUSH)
			{
				const Coord3D from=*o->getPosition();
				std::vector<Coord3D> blasts;
				for (Object *r=TheGameLogic->getFirstObject();r;r=r->getNextObject())
				{
					if (r->getTeam()!=own || r->isEffectivelyDead() || r->isContained() || !named(r,"InfantryTerrorist") ||
					    wingDist(from,*r->getPosition())>sqr(400.0f)) continue;
					blasts.push_back(*r->getPosition());
					if (r->getAI() && r->getAI()->getGoalObject()) blasts.push_back(*r->getAI()->getGoalObject()->getPosition());
				}
				if (!blasts.empty())
				{
					auto clearBlast=[&](const Coord3D &p) {
						for (const Coord3D &b:blasts) if (wingDist(p,b)<sqr(375.0f)) return FALSE;
						return TRUE;
					};
					if (ai->isMoving() && ai->getGoalPosition() && clearBlast(*ai->getGoalPosition()) &&
					    safeLeg(from,*ai->getGoalPosition())) continue;
					Region3D bounds; TheTerrainLogic->getExtent(&bounds);
					Coord3D best={}; Real cost=1.0e9f;
					for (Real radius:{400.0f,550.0f})
						for (Int j=0;j<12;++j)
						{
							const Real a=2.0f*PI*j/12.0f;
							Coord3D p={from.x+radius*Cos(a),from.y+radius*Sin(a),0};
							if (p.x<bounds.lo.x+65 || p.y<bounds.lo.y+65 || p.x>bounds.hi.x-65 || p.y>bounds.hi.y-65 || !clearBlast(p)) continue;
							p.z=TheTerrainLogic->getGroundHeight(p.x,p.y);
							Real length=0;
							if (!safePath(o,from,p,&length)) continue;
							const Real score=length+0.30f*WWMath::Sqrtf(wingDist(p,m_baseCenter));
							if (score<cost) { cost=score; best=p; }
						}
					if (cost<1.0e9f)
					{
						ai->aiMoveToPosition(&best,CMD_FROM_AI);
						if (TheGlobalData->m_aiTrace) printf("GX_RAID_WITHDRAW %u %d %d %.0f %.0f %d\n",now,me,int(o->getID()),best.x,best.y,int(blasts.size()));
					}
					else abortRaid(o);
					continue;
				}
			}
			// Before ordinary Technical production takes over, an empty demo
			// car should return rather than resume attacking the defended base.
			if (withdrawal && !handoff && !home && opening==OPENING_DEMOLITION_RUSH && now<240u*second)
			{
				const Coord3D from=*o->getPosition();
				const Coord3D *goal=ai->getGoalPosition();
				if (!ai->isMoving() || !goal || wingDist(*goal,m_baseCenter)>=wingDist(from,m_baseCenter) ||
				    !safeLeg(from,*goal))
					if (!safeMove(o,m_baseCenter)) abortRaid(o);
				continue;
			}
			// Emptied out in the field: while it knows of trucks elsewhere it waits for its raiders to climb back
			// in; otherwise it drives home and they stay to harass.
			Coord3D next;
			Bool elsewhere = FALSE, looking = FALSE;
			Bool waiting = FALSE;
			if (!home && raidDropPoint(opening, *o->getPosition(), &next, &elsewhere, &looking) && elsewhere)
				elsewhere = wingDist(next, *o->getPosition()) > sqr(600.0f);
			for (Object *r = TheGameLogic->getFirstObject(); r && !waiting && !home && elsewhere; r = r->getNextObject())
				waiting = r->getTeam() == own && !r->isEffectivelyDead() && !r->isContained() && (isRocket(r) || named(r, "Hijacker")) &&
				    r->getID() != m_hijackerID && (!muster || r->isKindOf(KINDOF_INFANTRY)) && wingDist(*r->getPosition(), *o->getPosition()) < sqr(700.0f);
			if (!home && !waiting && ai->isIdle())
			{
				if (escapeFlanks) { if (!safeMove(o, m_baseCenter)) abortRaid(o); }
				else ai->aiMoveToPosition(&m_baseCenter, CMD_FROM_AI);
			}
			continue;
		}
		raidOut = TRUE;
		const BodyModuleInterface *body = o->getBodyModule();
		const Bool hurt = body && body->getHealth() < 0.6f * body->getMaxHealth();
		if (recon)
		{
			const Coord3D from=*o->getPosition();
			const Coord3D *goal=ai->getGoalPosition();
			Bool moving=ai->isMoving() && goal && wingDist(from,*goal)>sqr(85.0f);
			Bool unsafe=FALSE, exposed=FALSE;
			for (const Defense &d : defenses) exposed |= wingDist(from,d.pos)<sqr(d.radius);
			if (moving)
			{
				unsafe=!safeLeg(from,*goal) || !raidBlastLeg(o,from,*goal);
				if (Path *path=ai->getPath())
				{
					PathNode *nearest=nullptr;
					Real nearestDist=1.0e9f;
					for (PathNode *n=path->getFirstNode();n;n=n->getNextOptimized())
						if (wingDist(from,*n->getPosition())<nearestDist) { nearest=n; nearestDist=wingDist(from,*n->getPosition()); }
					Coord3D at=from;
					unsafe=FALSE;
					for (PathNode *n=nearest?nearest->getNextOptimized():nullptr;n && !unsafe;n=n->getNextOptimized())
					{ unsafe=!safeLeg(at,*n->getPosition()) || !raidBlastLeg(o,at,*n->getPosition()); at=*n->getPosition(); }
					if (!unsafe) unsafe=!safeLeg(at,*goal) || !raidBlastLeg(o,at,*goal);
				}
			}
			if (TheGlobalData->m_aiTrace)
				printf("GX_RAID_STATE %u %d %d %.0f %.0f %.0f %d %.0f %.0f %d %d\n",now,me,int(o->getID()),from.x,from.y,body?body->getHealth():0.0f,aboard,goal?goal->x:from.x,goal?goal->y:from.y,int(unsafe),int(exposed));
			if (exposed || hurt)
			{
				// Do not cancel an already safe escape merely because the car
				// has not yet left the safety radius.
				if (!moving || unsafe) abortRaid(o);
				continue;
			}
			RaidSite site;
			// Visible prey near the car can justify stopping on the way to a
			// recon waypoint. Otherwise preserve the current safe movement.
			const Bool nearbySite=selectRaidSite(o,FALSE,&site);
			const Bool demoHandoff=handoff && opening==OPENING_DEMOLITION_RUSH;
			Coord3D exit={};
			if (nearbySite &&
			    wingDist(from,site.point)<sqr(demoHandoff ? 85.0f : 125.0f) &&
			    safeLeg(from,*site.target->getPosition()) && raidBlastLeg(o,from,site.point) &&
			    (!demoHandoff || (wingDist(from,*site.target->getPosition())>=sqr(170.0f) &&
			         m_demoRaidRide==INVALID_ID && chooseBlastExit(o,from,*site.target->getPosition(),&exit))))
			{
				if (demoHandoff)
				{
					m_demoRaidRide=o->getID();
					m_demoRaidTarget=site.target->getID();
					m_demoRaidDrop=from;
					m_demoRaidExit=exit;
					m_demoRaidStart=now;
					m_demoRaidReleased=FALSE;
					for (ObjectID &id:m_demoRaidCrew) id=INVALID_ID;
					Int count=0;
					// Keep a second sufficient group when possible.
					Int releaseCount=aboard;
					if (splitDemo && aboard>=4 && max(2,terroristsNeeded(site.target))<=aboard-2)
						releaseCount=max(2,terroristsNeeded(site.target));
					for (Object *r=TheGameLogic->getFirstObject();r && count<min(5,releaseCount);r=r->getNextObject())
						if (r->getContainedBy()==o && named(r,"InfantryTerrorist")) m_demoRaidCrew[count++]=r->getID();
					if (splitDemo)
					{
						if (releaseCount<aboard && count==releaseCount)
						{
							m_demoContinueRide=o->getID();
							ai->aiIdle(CMD_FROM_AI);
							for (ObjectID id:m_demoRaidCrew)
								if (Object *r=TheGameLogic->findObjectByID(id)) r->getAI()->aiExit(o,CMD_FROM_AI);
							if (TheGlobalData->m_aiTrace)
								printf("GX_RAID_SPLIT_PLAN %u %d %d %d %d %d\n",now,me,int(o->getID()),int(site.target->getID()),count,aboard-count);
						}
						else m_demoContinueRide=INVALID_ID;
					}
					if (TheGlobalData->m_aiTrace)
						printf("GX_RAID_HANDOFF_PLAN %u %d %d %d %.0f %.0f %.0f %.0f %d\n",now,me,int(o->getID()),int(m_demoRaidTarget),from.x,from.y,exit.x,exit.y,count);
				}
				if (TheGlobalData->m_aiTrace)
					for (Object *r=TheGameLogic->getFirstObject();r;r=r->getNextObject())
						if (r->getContainedBy()==o &&
						    (!splitDemo || !demoHandoff || m_demoContinueRide!=o->getID() ||
						     std::find(std::begin(m_demoRaidCrew),std::end(m_demoRaidCrew),r->getID())!=std::end(m_demoRaidCrew)))
							printf("GX_RAID_CARGO %u %d %d %d %d\n",now,me,int(o->getID()),int(r->getID()),int(site.target->getID()));
				const Bool partial=splitDemo && demoHandoff && m_demoContinueRide==o->getID();
				if (!partial) ai->aiEvacuate(FALSE,CMD_FROM_AI);
				if (TheGlobalData->m_aiTrace) printf("GX_RAID_DROP %u %d %d %d %d\n",now,me,int(o->getID()),int(opening),
				    partial?max(2,terroristsNeeded(site.target)):aboard);
				continue;
			}
			if (withdrawal && nearbySite && (!moving || !goal || wingDist(*goal,site.point)>sqr(175.0f)) &&
			    safeMove(o,site.point))
			{
				if (TheGlobalData->m_aiTrace) printf("GX_RAID_GO %u %d %d %d %d %.0f %.0f\n",now,me,int(o->getID()),int(opening),aboard,site.point.x,site.point.y);
				continue;
			}
			if (moving && !unsafe) continue;
			if (selectRaidSite(o,TRUE,&site))
			{
				if (safeMove(o,site.point))
				{
					if (TheGlobalData->m_aiTrace) printf("GX_RAID_GO %u %d %d %d %d %.0f %.0f\n",now,me,int(o->getID()),int(opening),aboard,site.point.x,site.point.y);
					continue;
				}
			}
			if (previousBlastActive(o))
			{
				// No safe immediate route: wait for the first detonation instead of crossing it.
				if (!ai->isIdle()) ai->aiIdle(CMD_FROM_AI);
				if (TheGlobalData->m_aiTrace) printf("GX_RAID_BLAST_HOLD %u %d %d %d\n",now,me,int(o->getID()),int(m_demoPreviousTarget));
				continue;
			}
			if (!home || (retreatReserved && wingDist(from,m_baseCenter)>sqr(450.0f))) abortRaid(o);
			else ai->aiIdle(CMD_FROM_AI);
			continue;
		}
		Coord3D drop;
		Bool prey = FALSE, searching = FALSE;
		const Bool haveDrop = raidDropPoint(opening, *o->getPosition(), &drop, &prey, &searching) && reachableDrop(o, &drop, prey);
		const Bool there = haveDrop && !searching && wingDist(*o->getPosition(), drop) < sqr(250.0f);
		if (safeRaids)
		{
			// Reassess the actual path selected by the pathfinder, which may bend
			// around cliffs or water into a defense even if a straight line is safe.
			Bool unsafe = FALSE;
			Coord3D at = *o->getPosition();
			if (ai->isMoving() && ai->getGoalPosition())
			{
				unsafe = !safeLeg(at, *ai->getGoalPosition());
				if (Path *path = ai->getPath())
				{
					if (fast) unsafe = FALSE;
					PathNode *closest = nullptr;
					Real nearestDist = 1.0e9f;
					for (PathNode *n = path->getFirstNode(); n; n = n->getNextOptimized())
						if (wingDist(at, *n->getPosition()) < nearestDist) { nearestDist = wingDist(at, *n->getPosition()); closest = n; }
					for (PathNode *n = closest ? closest->getNextOptimized() : nullptr; n && !unsafe; n = n->getNextOptimized())
					{
						unsafe = !safeLeg(at, *n->getPosition());
						at = *n->getPosition();
					}
				}
			}
			if (unsafe || (hurt && !home) || (there && !safeLeg(*o->getPosition(), drop)))
			{
				abortRaid(o);
				continue;
			}
		}
		// Janis: raiders in an enemy base keep it busy. At the pile with no truck in sight they get out all
		// the same and wait for the trucks the enemy rebuilds; the Technical drives home.
		if ((there && (prey || ai->isIdle())) || (hurt && !home))
		{
			ai->aiEvacuate(FALSE, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_RAID_DROP %u %d %d %d %d\n", now, me, int(o->getID()), int(opening), aboard);
		}
		else if ((ai->isIdle() || prey) && haveDrop && !onDetour(o, drop) &&
		         (!fast || !ai->isMoving() || !ai->getGoalPosition() || wingDist(*ai->getGoalPosition(), drop) > sqr(150.0f)))
		{
			// A fully loaded transport uses this path immediately. Respect an
			// active detour (above), and only plan a new flank on departure.
			if (!(home || ai->isIdle()) || !tryFlank(o, drop))
				if (!safeMove(o, drop)) { abortRaid(o); continue; }
			if (TheGlobalData->m_aiTrace)
				printf("GX_RAID_GO %u %d %d %d %d %.0f %.0f\n", now, me, int(o->getID()), int(opening), aboard, drop.x, drop.y);
		}
	}
	// Three terrorists suffice for a supply building or power plant. For an
	// early opening with a known suitable target, launch without a fifth.
	if (fast && ride && opening == OPENING_DEMOLITION_RUSH && riding >= 3 && (!splitDemo || now>=135u*second))
		if (const Object *target = demolitionTarget(*ride->getPosition()))
			wantTerrorists = min(wantTerrorists, terroristsNeeded(target));
	// Full at home: go. Not after the opening's time.
	Coord3D drop;
	Bool prey = FALSE, searching = FALSE;
	RaidSite launchSite;
	if (ride && riding >= wantHijackers + wantRockets + wantTerrorists && now <= lastLaunch * second &&
	    (!retreatReserved || now>=m_raidAbortUntil) &&
	    (recon ? selectRaidSite(ride,TRUE,&launchSite) :
	    (raidDropPoint(opening, *ride->getPosition(), &drop, &prey, &searching) && reachableDrop(ride, &drop, prey))))
	{
		// GeneralsX @feature Codex 20/12/2026 Optional test rule: take a reachable flank even
		// before enemy defenses are seen. Compare paired seeds with rules 194 and 195.
		if (recon) drop=launchSite.point;
		Bool flanked = tryFlank(ride, drop);
		if (TheGameLogic->followsAIRules(AI_RULES_TEST_RAID_FLANKS) &&
		    !TheGameLogic->followsAIRules(AI_RULES_FORWARD_STAGING))
		{
			Int opponents = 0;
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				Player *p = ThePlayerList->getNthPlayer(i);
				if (p != m_player && p->isPlayableSide() && p->isPlayerActive() &&
				    m_player->getRelationship(p->getDefaultTeam()) == ENEMIES)
					++opponents;
			}
			const Coord3D &from = *ride->getPosition();
			const Real length = WWMath::Sqrtf(wingDist(from, drop));
			if (opponents == 1 && length > 1100.0f)
			{
				Region3D extent;
				TheTerrainLogic->getExtent(&extent);
				const Real dx = (drop.x - from.x) / length;
				const Real dy = (drop.y - from.y) / length;
				const Real offset = min(700.0f, length * 0.35f);
				const Int preferred = openingStyle(m_player) == 1 ? -1 : 1;
				Coord3D best = {};
				Real bestThreat = 0.0f;
				for (Int side : {preferred, -preferred})
				{
					Coord3D flank = {from.x + dx * length * 0.65f - dy * side * offset,
					                 from.y + dy * length * 0.65f + dx * side * offset, 0.0f};
					if (flank.x <= extent.lo.x + 100.0f || flank.y <= extent.lo.y + 100.0f ||
					    flank.x >= extent.hi.x - 100.0f || flank.y >= extent.hi.y - 100.0f)
						continue;
					flank.z = TheTerrainLogic->getGroundHeight(flank.x, flank.y);
					const auto &loco = ride->getAI()->getLocomotorSet();
					if (!TheAI->pathfinder()->clientSafeQuickDoesPathExist(loco, &from, &flank) ||
					    !TheAI->pathfinder()->clientSafeQuickDoesPathExist(loco, &flank, &drop))
						continue;
					const Real threat = threatAlong(from, flank, FALSE) + threatAlong(flank, drop, FALSE);
					if (!flanked || threat < bestThreat)
					{
						flanked = TRUE;
						best = flank;
						bestThreat = threat;
					}
				}
				if (flanked && bestThreat <= threatAlong(from, drop, FALSE))
				{
					ride->getAI()->aiMoveToPosition(&best, CMD_FROM_AI);
					if (TheGlobalData->m_aiTrace)
						printf("GX_RAID_FLANK %u %d %d %.0f %.0f\n", now, me, int(ride->getID()), best.x, best.y);
				}
				else
					flanked = FALSE;
			}
		}
		if (!flanked && !safeMove(ride, drop))
		{
			abortRaid(ride);
			return;
		}
		if (compactLock) m_compactRaidRide=ride->getID();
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
		    reservedDemoRaidUnit(o->getID()) || o->getID() == m_hijackerID ||
		    ((muster || (accelerate && (!validated || compactDemo))) && !o->isKindOf(KINDOF_INFANTRY)) || wingDist(*o->getPosition(), m_baseCenter) < homeSqr)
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
			if (thief && vehicle && usefulHijackVehicle(e) && d < 900.0f && TheActionManager->canHijackVehicle(o, e, CMD_FROM_AI))
			{
				if (accelerate && (!validated || opening==OPENING_HIJACK_RUSH) && movesUnseen(o) &&
				    (detectorNear(*e->getPosition(),350.0f) ||
				     !safeSneakPath(o,*o->getPosition(),maverickComputeOffsetToward(*e->getPosition(),*o->getPosition(),45.0f)))) continue;
				worth = (e->isKindOf(KINDOF_DOZER) ? 3000.0f : 1000.0f) - d;
			}
			else if (rocket && d < 600.0f)
			{
				// Let an actual nearby Hijacker steal valuable vehicles rather
				// than killing them first with a rocket.
				if (accelerate && opening==OPENING_HIJACK_RUSH && e->isKindOf(KINDOF_DOZER))
				{
					Bool steal=FALSE;
					for (Object *r=TheGameLogic->getFirstObject();r && !steal;r=r->getNextObject())
						steal=r->getTeam()==own && !r->isEffectivelyDead() && !r->isContained() &&
						      named(r,"InfantryHijacker") && wingDist(*r->getPosition(),*e->getPosition())<sqr(500.0f) &&
						      TheActionManager->canHijackVehicle(r,e,CMD_FROM_AI);
					if (steal) continue;
				}
				// Janis: supply trucks, then dozers, then tanks and power plants.
				worth = (e->isKindOf(KINDOF_HARVESTER) ? 3000.0f : e->isKindOf(KINDOF_DOZER) ? 2500.0f : vehicle ? 1500.0f :
				         e->isKindOf(KINDOF_FS_POWER) ? 1200.0f : supply ? 800.0f : 0.0f) - d;
			}
			else if (bomber && e->isKindOf(KINDOF_STRUCTURE) && d < 500.0f)
			{
				if (recon)
				{
					if (isRaidDefense(e) || !demolitionRank(e)) continue;
					const Coord3D approach=maverickComputeOffsetToward(*e->getPosition(),*o->getPosition(),55.0f);
					if (!safeLeg(*o->getPosition(),approach) ||
					    !TheAI->pathfinder()->clientSafeQuickDoesPathExist(o->getAI()->getLocomotorSet(),o->getPosition(),&approach)) continue;
				}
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
	if (raidOut || now > lastLaunch * second || (retreatReserved && now<m_raidAbortUntil))
		return;
	Int queued = 0;
	if (!ride)
	{
		const ThingTemplate *technical = buildableUnit("VehicleTechnical", &queued);
		if (technical && !queued)
			if (queueMaverickDefaultTeamUnit(technical, FALSE) && fast && TheGlobalData->m_aiTrace) printf("GX_RAID_RECRUIT %u %d Technical 0 %d\n", now, me, queued);
		if (!fast) return;
	}
	const char *parts[3] = { fast ? "InfantryHijacker" : "Hijacker", fast ? "InfantryTunnelDefender" : "TunnelDefender", fast ? "InfantryTerrorist" : "Terrorist" };
	const Int wants[3] = { wantHijackers, wantRockets, wantTerrorists };
	if (earlyBatch && opening==OPENING_HIJACK_RUSH)
	{
		// Recruit independently of the vehicle's rendezvous movement.
		for (Int k=0;k<2;++k)
		{
			Int have=0, pending=0;
			for (Object *r=TheGameLogic->getFirstObject();r;r=r->getNextObject())
				if (r->getTeam()==own && !r->isEffectivelyDead() && named(r,parts[k]) &&
				    r->getID()!=m_hijackerID && r->getID()!=m_scoutID[0] && r->getID()!=m_scoutID[1] &&
				    ((ride && r->getContainedBy()==ride) || (!r->isContained() && wingDist(*r->getPosition(),m_baseCenter)<homeSqr))) ++have;
			const ThingTemplate *unit=buildableUnit(parts[k],&pending);
			if (unit && have+pending<wants[k] && queueMaverickDefaultTeamUnit(unit,FALSE,wants[k]-have-pending,TRUE) && TheGlobalData->m_aiTrace)
				printf("GX_RAID_RECRUIT %u %d %s %d %d\n",now,me,parts[k],have,pending);
		}
	}
	// GeneralsX @feature Codex 21/12/2026 Meet separated crew members in
	// the safe home area. The vehicle is faster than infantry and can clear
	// the war factory's footprint; stop once an eligible passenger is close.
	if (withdrawal && ride && riding < wantHijackers+wantRockets+wantTerrorists)
	{
		const Coord3D from=*ride->getPosition();
		Object *nearest=nullptr;
		Real dist=1.0e9f;
		Int free=0, boarding=0;
		for (Object *r=TheGameLogic->getFirstObject();r;r=r->getNextObject())
		{
			if (r->getTeam()!=own || r->isEffectivelyDead() || r->isContained() || !r->getAI() ||
			    r->getID()==m_hijackerID || r->getID()==m_scoutID[0] || r->getID()==m_scoutID[1] ||
			    wingDist(*r->getPosition(),m_baseCenter)>=homeSqr ||
			    !ride->getContain()->isValidContainerFor(r,true)) continue;
			Bool wanted=FALSE;
			for (Int k=0;k<3;++k) wanted |= wants[k]>0 && named(r,parts[k]);
			if (!wanted) continue;
			++free;
			boarding += r->getAI()->getEnterTarget()==ride;
			if (r->getAI()->isAttacking()) continue;
			const Real d=wingDist(from,*r->getPosition());
			if (d<dist) { dist=d; nearest=r; }
		}
		if (TheGlobalData->m_aiTrace && (now+13*me)%(5*second)==0)
			printf("GX_RAID_MUSTER %u %d %d %d %d %d %.0f %.0f %.0f\n",now,me,int(ride->getID()),riding,free,boarding,from.x,from.y,nearest?WWMath::Sqrtf(dist):-1.0f);
		if (muster)
		{
			if (m_raidMusterRide != ride->getID() || m_raidMusterAboard != riding)
			{
				m_raidMusterRide=ride->getID();
				m_raidMusterAboard=riding;
				m_raidMusterProgress=now;
				m_raidMusterMovingUntil=0;
			}
			if (now < m_raidMusterMovingUntil && ride->getAI()->isMoving()) return;
			if (nearest && dist <= sqr(170.0f) && now-m_raidMusterProgress >= 5u*second)
			{
				// A stationary transport sometimes blocks entry beside the factory.
				// Choose a clear rendezvous, reachable for both the vehicle and crew.
				Real best=1.0e9f;
				Coord3D goal{};
				Region3D bounds; TheTerrainLogic->getExtent(&bounds);
				for (Int ring=0; ring<2; ++ring)
					for (Int i=0; i<8; ++i)
					{
						const Real a=i*PI/4.0f, radius=ring?140.0f:90.0f;
						Coord3D p={from.x+radius*Cos(a),from.y+radius*Sin(a),0.0f};
						if (p.x<bounds.lo.x+65 || p.y<bounds.lo.y+65 || p.x>bounds.hi.x-65 || p.y>bounds.hi.y-65 ||
						    wingDist(p,m_baseCenter)>=homeSqr) continue;
						const Real crewDist=wingDist(p,*nearest->getPosition());
						if (crewDist<sqr(45.0f) || crewDist>sqr(200.0f)) continue;
						Bool clear=TRUE;
						for (Object *b=TheGameLogic->getFirstObject(); b; b=b->getNextObject())
							if (!b->isEffectivelyDead() && b->isKindOf(KINDOF_STRUCTURE) &&
							    wingDist(p,*b->getPosition())<sqr(b->getGeometryInfo().getBoundingCircleRadius()+35.0f))
								{ clear=FALSE; break; }
						if (!clear) continue;
						p.z=TheTerrainLogic->getGroundHeight(p.x,p.y);
						if (!TheAI->pathfinder()->clientSafeQuickDoesPathExist(nearest->getAI()->getLocomotorSet(),nearest->getPosition(),&p)) continue;
						Real length=0;
						if (!safePath(ride,from,p,&length)) continue;
						const Real score=length+WWMath::Sqrtf(crewDist);
						if (score<best) { best=score; goal=p; }
					}
				if (best<1.0e9f)
				{
					ride->getAI()->aiMoveToPosition(&goal,CMD_FROM_AI);
					if (TheGlobalData->m_aiTrace)
						printf("GX_RAID_MUSTER_RELOCATE %u %d %d %.0f %.0f %u\n",now,me,int(ride->getID()),goal.x,goal.y,now-m_raidMusterProgress);
					m_raidMusterProgress=now;
					m_raidMusterMovingUntil=now+3u*second;
					return;
				}
				m_raidMusterProgress=now;
			}
		}
		if (nearest && dist>sqr(170.0f))
		{
			const Coord3D meet=maverickComputeOffsetToward(*nearest->getPosition(),from,70.0f);
			if (wingDist(meet,m_baseCenter)<homeSqr && safePath(ride,from,meet))
			{
				AIUpdateInterface *ai=ride->getAI();
				if (!ai->isMoving() || !ai->getGoalPosition() || wingDist(*ai->getGoalPosition(),meet)>sqr(90.0f))
					ai->aiMoveToPosition(&meet,CMD_FROM_AI);
				return;
			}
		}
	}
	for (Int k = 0; k < 3; ++k)
	{
		if (wants[k] == 0)
			continue;
		Int have = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTeam() == own && !o->isEffectivelyDead() && named(o, parts[k]) && o->getID() != m_hijackerID &&
			    (!withdrawal || (o->getID() != m_scoutID[0] && o->getID() != m_scoutID[1])) &&
			    (((!fast || ride) && o->getContainedBy() == ride) || ((!fast || !o->isContained()) && wingDist(*o->getPosition(), m_baseCenter) < homeSqr)))
				++have;
		queued = 0;
		const ThingTemplate *unit = buildableUnit(parts[k], &queued);
		if (unit && have + queued < wants[k] && !(earlyBatch && opening==OPENING_HIJACK_RUSH))
			if (queueMaverickDefaultTeamUnit(unit, FALSE, fast ? wants[k] - have - queued : 1) && fast && TheGlobalData->m_aiTrace) printf("GX_RAID_RECRUIT %u %d %s %d %d\n", now, me, parts[k], have, queued);
		if (!ride) continue;
		Int seats = wants[k];
		if (withdrawal)
			for (Object *o=TheGameLogic->getFirstObject();o;o=o->getNextObject())
				if (o->getContainedBy()==ride && named(o,parts[k])) --seats;
		for (Object *o = TheGameLogic->getFirstObject(); o && seats > 0; o = o->getNextObject())
		{
			if (o->getTeam() != own || o->isEffectivelyDead() || !o->getAI() || !named(o, parts[k]) || o->getID() == m_hijackerID ||
			    (withdrawal && (o->getID() == m_scoutID[0] || o->getID() == m_scoutID[1])))
				continue;
			if (o->getContainedBy() == ride)
			{
				if (!withdrawal) --seats;
				continue;
			}
			if (o->isContained() || o->getAI()->isAttacking() || wingDist(*o->getPosition(), m_baseCenter) >= homeSqr ||
			    !ride->getContain()->isValidContainerFor(o, true))
				continue;
			--seats;
			if (fast && !ride->getAI()->isIdle()) ride->getAI()->aiIdle(CMD_FROM_AI);
			// GoalObject can outlive a failed Enter state. Use the actual
			// enter state, and refresh a nearby blocked attempt periodically.
			if (withdrawal)
			{
				if (o->getAI()->getEnterTarget()==ride &&
				    ((now+13*me)%(5*second)!=0 || wingDist(*o->getPosition(),*ride->getPosition())>sqr(160.0f)))
					continue;
			}
			else if (o->getAI()->getGoalObject() == ride) continue;
			o->getAI()->aiEnter(ride, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_RAID_LOAD %u %d %d %s %d\n", now, me, int(o->getID()), o->getTemplate()->getName().str(), int(ride->getID()));
		}
	}
}
