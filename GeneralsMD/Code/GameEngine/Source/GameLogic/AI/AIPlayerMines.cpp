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

// AIPlayerMines.cpp //////////////////////////////////////////////////////////////////////////////
// GeneralsX @feature ClaudeCode 23/12/2026 Janis: China buys mines for single buildings, laid in a ring round them and
// hidden until one goes off. In a 3v5 against Rush AIs one ring of mines killed 13 units, all but the first after a
// mine there had gone off. A player who sees a blast knows the building is mined, and that the player's other
// buildings may be; force fire at the ground tells. The AI now learns the same way and keeps its infantry and light
// vehicles out of the rings. China AIs buy mines for their exposed buildings.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"
#include "Common/Upgrade.h"
#include "GameLogic/Weapon.h"

using namespace MaverickAI;

namespace
{
// Mines lie just outside a building's footprint.
const Real RING_MARGIN = 45.0f;
// A vehicle with this much health left takes a mine or two; one with less does not.
const Real LIGHT_HEALTH = 400.0f;
const Int MAX_RINGS = 48;

struct Ring
{
	Coord3D center;
	Real radius;
	ObjectID building;
	Bool suspect;
};

Real ringOf(const Object *building)
{
	return building->getGeometryInfo().getBoundingCircleRadius() + RING_MARGIN;
}

// Infantry and light vehicles, which a mine kills. Dozers and workers clear mines rather than fear them.
Bool fearsMines(const Object *u)
{
	if (u->isEffectivelyDead() || u->isContained() || !u->getAI() || u->isKindOf(KINDOF_STRUCTURE) ||
	    u->isKindOf(KINDOF_AIRCRAFT) || u->isKindOf(KINDOF_DOZER) || u->isKindOf(KINDOF_HARVESTER) ||
	    u->isKindOf(KINDOF_PROJECTILE) || u->isKindOf(KINDOF_IMMOBILE))
		return FALSE;
	if (u->isKindOf(KINDOF_INFANTRY))
		return TRUE;
	return u->isKindOf(KINDOF_VEHICLE) && u->getBodyModule()->getHealth() < LIGHT_HEALTH;
}

// The squared distance from c to the walk from a to b, on the ground.
Real walkDistSqr(const Coord3D &a, const Coord3D &b, const Coord3D &c)
{
	const Real dx = b.x - a.x, dy = b.y - a.y;
	const Real len = dx * dx + dy * dy;
	Real t = len > 0.0f ? ((c.x - a.x) * dx + (c.y - a.y) * dy) / len : 0.0f;
	t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
	return sqr(a.x + t * dx - c.x) + sqr(a.y + t * dy - c.y);
}

// The spot on the ring's edge, or 'out' beyond it, on the side of 'from'.
Coord3D besideRing(const Ring &ring, const Coord3D &from, Real out)
{
	Real dx = from.x - ring.center.x, dy = from.y - ring.center.y;
	const Real len = sqrtf(dx * dx + dy * dy);
	if (len < 1.0f)
	{
		dx = 1.0f;
		dy = 0.0f;
	}
	else
	{
		dx /= len;
		dy /= len;
	}
	Coord3D at = {ring.center.x + dx * (ring.radius + out), ring.center.y + dy * (ring.radius + out), 0.0f};
	at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
	return at;
}

// Trace only (never decides anything): mines actually lying within 200 of a spot.
Int minesNearForTrace(const Coord3D &at)
{
	Int n = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->isKindOf(KINDOF_MINE) && !o->isEffectivelyDead() && wingDist(*o->getPosition(), at) < sqr(200.0f))
			++n;
	return n;
}

Bool canWalk(const Object *unit, const Coord3D &to)
{
	const AIUpdateInterface *ai = unit->getAI();
	return ai && TheAI->pathfinder()->clientSafeQuickDoesPathExist(ai->getLocomotorSet(), unit->getPosition(), &to);
}
}

// Called as a mine goes off under 'trigger' or under its fire: the trigger's player and its allies learn the building.
void AIPlayer::mineWentOff(const Object *mine, const Object *trigger)
{
	const Player *by = trigger ? trigger->getControllingPlayer() : nullptr;
	if (!mine || !by || trigger == mine)
		return;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		AIPlayer *ai = p ? p->getComputerController() : nullptr;
		if (!ai || p->getRelationship(mine->getTeam()) != ENEMIES)
			continue;
		if (p != by && (p->getRelationship(by->getDefaultTeam()) != ALLIES || by->getRelationship(p->getDefaultTeam()) != ALLIES))
			continue;
		ai->learnMinedBuilding(mine);
	}
}

// Every rule set learns (it changes no order); only the mine memory's acts on it.
void AIPlayer::learnMinedBuilding(const Object *mine)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const Player *layer = mine->getControllingPlayer();
	if (!layer)
		return;
	Object *building = TheGameLogic->findObjectByID(mine->getProducerID());
	if (building && (!building->isKindOf(KINDOF_STRUCTURE) || building->isEffectivelyDead()))
		building = nullptr;
	const Coord3D center = building ? *building->getPosition() : *mine->getPosition();
	const Real reach = sqrtf(wingDist(*mine->getPosition(), center)) + mine->getGeometryInfo().getBoundingCircleRadius() + 25.0f;
	// A field of no building's (the Cluster Mines power) is as wide as the mines seen in it.
	const Real radius = max(building ? ringOf(building) : 150.0f, reach);
	Int slot = -1, oldest = 0;
	for (Int i = 0; i < 16 && slot < 0; ++i)
	{
		const MinedRing &r = m_minedRings[i];
		if (r.seen && (building ? r.building == building->getID() : r.building == INVALID_ID && wingDist(r.center, center) < sqr(250.0f)))
			slot = i;
		else if (m_minedRings[i].seen < m_minedRings[oldest].seen)
			oldest = i;
	}
	MinedRing &ring = m_minedRings[slot >= 0 ? slot : oldest];
	if (slot < 0)
		ring = MinedRing();
	ring.building = building ? building->getID() : INVALID_ID;
	ring.owner = layer->getPlayerIndex();
	if (building || slot < 0)
		ring.center = center;
	ring.radius = max(ring.radius, building ? radius : sqrtf(wingDist(ring.center, *mine->getPosition())) + 60.0f);
	ring.seen = now;
	ring.gone = 0;
	// Blasts counted over two minutes: a field that keeps killing is worth a builder's trip.
	if (!ring.firstBlast || now - ring.firstBlast > 120u * LOGICFRAMES_PER_SECOND)
	{
		ring.firstBlast = now;
		ring.blasts = 0;
	}
	++ring.blasts;
	if (ring.owner >= 0 && ring.owner < 32)
		m_mineLayers |= 1u << ring.owner;
	for (Int i = 0; building && i < 16; ++i)
		if (m_mineFree[i] == building->getID())
			m_mineFree[i] = INVALID_ID;
	if (building && m_mineProbeBuilding == building->getID())
	{
		m_mineProbeBuilding = INVALID_ID;
		m_mineProbeUntil = 0;
	}
	if (slot < 0 && TheGlobalData->m_aiTrace)
		printf("GX_MINE_LEARN %u %d %d %d %s %.0f %.0f %.0f\n", now, m_player->getPlayerIndex(), ring.owner,
		       int(ring.building), building ? building->getTemplate()->getName().str() : "-", center.x, center.y, ring.radius);
}

void AIPlayer::keepOutOfMines(UnsignedInt now)
{
	if (!TheGameLogic->followsAIRules(AI_RULES_MINE_MEMORY))
		return;
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	const Int me = m_player->getPlayerIndex();

	// Rings known to be mined, kept a while after their building falls, as its mines go off one by one.
	Ring rings[MAX_RINGS];
	Int count = 0;
	for (MinedRing &r : m_minedRings)
	{
		if (!r.seen)
			continue;
		if (r.building != INVALID_ID)
		{
			const Object *b = TheGameLogic->findObjectByID(r.building);
			if (!b || b->isEffectivelyDead())
			{
				if (!r.gone)
					r.gone = now;
				if (now - r.gone > 20 * second)
				{
					r = MinedRing();
					continue;
				}
			}
		}
		else if (now - r.seen > 240 * second)
		{
			r = MinedRing();
			continue;
		}
		rings[count++] = {r.center, r.radius, r.building, FALSE};
	}

	// A probe that set nothing off clears its building.
	if (m_mineProbeBuilding != INVALID_ID && now >= m_mineProbeUntil)
	{
		if (TheGlobalData->m_aiTrace)
			printf("GX_MINE_PROBE_CLEAR %u %d %d\n", now, me, int(m_mineProbeBuilding));
		m_mineFree[m_mineFreeNext] = m_mineProbeBuilding;
		m_mineFreeNext = (m_mineFreeNext + 1) % 16;
		m_mineProbeBuilding = INVALID_ID;
	}

	// The other buildings of a player who mines may be mined too.
	if (m_mineLayers)
		for (Object *o = TheGameLogic->getFirstObject(); o && count < MAX_RINGS; o = o->getNextObject())
		{
			const Player *owner = o->getControllingPlayer();
			const Int idx = owner ? owner->getPlayerIndex() : -1;
			if (idx < 0 || idx >= 32 || !(m_mineLayers & (1u << idx)) || !o->isKindOf(KINDOF_STRUCTURE) || o->isEffectivelyDead() ||
			    o->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL) || m_player->getRelationship(o->getTeam()) != ENEMIES || !maverickKnowsAbout(o, me))
				continue;
			Bool known = FALSE;
			for (Int i = 0; i < count && !known; ++i)
				known = rings[i].building == o->getID();
			for (Int i = 0; i < 16 && !known; ++i)
				known = m_mineFree[i] == o->getID();
			if (!known)
				rings[count++] = {*o->getPosition(), ringOf(o), o->getID(), TRUE};
		}

	// Units that went round a ring take up their walk again.
	for (MineDodge &d : m_mineDodge)
	{
		if (d.unit == INVALID_ID)
			continue;
		Object *u = TheGameLogic->findObjectByID(d.unit);
		if (!u || u->isEffectivelyDead() || !u->getAI())
		{
			d = MineDodge();
			continue;
		}
		const Bool arrived = wingDist(*u->getPosition(), d.way) < sqr(60.0f);
		if (d.resumeSet && (arrived || now >= d.until) && !u->getAI()->getCurrentVictim())
		{
			if (d.resumeAttack)
				u->getAI()->aiAttackMoveToPosition(&d.resume, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			else
				u->getAI()->aiMoveToPosition(&d.resume, CMD_FROM_AI);
			d = MineDodge();
		}
		else if (now >= d.until)
			d = MineDodge();
	}
	if (!count)
		return;

	auto dodging = [&](ObjectID id) -> MineDodge * {
		for (MineDodge &d : m_mineDodge)
			if (d.unit == id)
				return &d;
		return nullptr;
	};
	auto dodge = [&](Object *u, UnsignedInt seconds, const Coord3D &way, const Coord3D *resume, Bool attack) {
		Int slot = -1;
		for (Int i = 0; i < 32 && slot < 0; ++i)
			if (m_mineDodge[i].unit == u->getID())
				slot = i;
		for (Int i = 0; i < 32 && slot < 0; ++i)
			if (m_mineDodge[i].unit == INVALID_ID)
				slot = i;
		if (slot < 0)
			return;
		MineDodge &d = m_mineDodge[slot];
		d.unit = u->getID();
		d.until = now + seconds * second;
		d.way = way;
		d.resumeSet = resume != nullptr;
		if (resume)
			d.resume = *resume;
		d.resumeAttack = attack;
	};

	for (Object *u = TheGameLogic->getFirstObject(); u; u = u->getNextObject())
	{
		if (u->getControllingPlayer() != m_player || !fearsMines(u) || isBlastTank(u->getID()) || reservedDemoRaidUnit(u->getID()))
			continue;
		AIUpdateInterface *ai = u->getAI();
		const Coord3D pos = *u->getPosition();
		// A unit going round a ring is left to it until it is round: checked every half second, a unit pushed back
		// toward its target turned on the spot inside the mines.
		if (dodging(u->getID()))
			continue;
		const Object *victim = ai->getCurrentVictim();
		const Coord3D *goal = ai->isMoving() ? ai->getGoalPosition() : nullptr;
		// Where the unit will stop: in its weapon's range of its victim, or at its goal.
		Coord3D end = pos;
		Bool going = FALSE;
		if (victim)
		{
			const Weapon *w = u->getCurrentWeapon();
			const Real range = (w ? w->getAttackRange(u) : 0.0f) * 0.9f + victim->getGeometryInfo().getBoundingCircleRadius();
			const Real dist = sqrtf(wingDist(pos, *victim->getPosition()));
			if (dist > range && dist > 1.0f)
			{
				const Real t = (dist - range) / dist;
				end.x = pos.x + (victim->getPosition()->x - pos.x) * t;
				end.y = pos.y + (victim->getPosition()->y - pos.y) * t;
				going = TRUE;
			}
		}
		else if (goal)
		{
			end = *goal;
			going = TRUE;
		}

		// The walk ahead: the path's next 600, or the straight line to where it stops.
		Coord3D legs[8];
		Int legCount = 0;
		legs[legCount++] = pos;
		Path *path = going && ai->isMoving() ? ai->getPath() : nullptr;
		if (path)
		{
			PathNode *closest = nullptr;
			Real dist = 1.0e9f;
			for (PathNode *n = path->getFirstNode(); n; n = n->getNextOptimized())
				if (wingDist(pos, *n->getPosition()) < dist)
				{
					closest = n;
					dist = wingDist(pos, *n->getPosition());
				}
			Real walked = 0.0f;
			for (PathNode *n = closest ? closest->getNextOptimized() : nullptr; n && legCount < 7 && walked < 600.0f; n = n->getNextOptimized())
			{
				walked += sqrtf(wingDist(legs[legCount - 1], *n->getPosition()));
				legs[legCount++] = *n->getPosition();
			}
		}
		if (going && (!path || legCount < 7))
			legs[legCount++] = end;

		const Ring *hit = nullptr;
		Bool inside = FALSE;
		for (Int i = 0; i < count; ++i)
		{
			const Ring &r = rings[i];
			const Real at = wingDist(pos, r.center);
			if (at < sqr(r.radius))
			{
				hit = &r;
				inside = TRUE;
				break;
			}
			if (at > sqr(r.radius + 650.0f) || (hit && at >= wingDist(pos, hit->center)))
				continue;
			for (Int l = 1; l < legCount; ++l)
				if (walkDistSqr(legs[l - 1], legs[l], r.center) < sqr(r.radius))
				{
					hit = &r;
					break;
				}
		}
		if (!hit)
			continue;
		const Ring &ring = *hit;
		const Bool attackMove = ai->getCurrentStateID() == AI_ATTACK_MOVE_TO;
		const Bool endInside = wingDist(end, ring.center) < sqr(ring.radius);
		const Coord3D *resume = goal && !endInside ? goal : nullptr;
		const char *how = "out";

		if (inside)
		{
			// Inside already: out the shortest way.
			const Coord3D out = besideRing(ring, pos, 50.0f);
			ai->aiMoveToPosition(&out, CMD_FROM_AI);
			dodge(u, 4, out, resume, attackMove);
		}
		else
		{
			// A suspect ring is fired at first by one of ours with a splash weapon near.
			if (ring.suspect && m_mineProbeBuilding == INVALID_ID)
			{
				Object *prober = nullptr;
				for (Object *o = TheGameLogic->getFirstObject(); o && !prober; o = o->getNextObject())
				{
					if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || o->isContained() || !o->getAI() ||
					    o->isKindOf(KINDOF_AIRCRAFT) || o->isKindOf(KINDOF_STRUCTURE) || dodging(o->getID()) ||
					    wingDist(*o->getPosition(), pos) > sqr(400.0f))
						continue;
					const Weapon *w = o->getCurrentWeapon();
					if (w && w->getPrimaryDamageRadius(o) >= 5.0f && w->getAttackRange(o) >= 100.0f)
						prober = o;
				}
				if (prober)
				{
					const Coord3D at = besideRing(ring, *prober->getPosition(), -RING_MARGIN + 15.0f);
					prober->getAI()->aiAttackPosition(&at, 3, CMD_FROM_AI);
					dodge(prober, 6, at, nullptr, FALSE);
					m_mineProbeBuilding = ring.building;
					m_mineProbeUntil = now + 8 * second;
					if (TheGlobalData->m_aiTrace)
						printf("GX_MINE_PROBE %u %d %d %s %d %.0f %.0f\n", now, me, int(prober->getID()),
						       prober->getTemplate()->getName().str(), int(ring.building), at.x, at.y);
					if (prober == u)
						continue;
				}
			}

			if (endInside)
			{
				// What it was going for lies in the ring: another enemy outside every ring, or wait at the edge.
				Object *other = nullptr;
				Real best = sqr(450.0f);
				for (Object *e = TheGameLogic->getFirstObject(); e; e = e->getNextObject())
				{
					if (e->isEffectivelyDead() || e->isKindOf(KINDOF_AIRCRAFT) || e->isKindOf(KINDOF_MINE) ||
					    m_player->getRelationship(e->getTeam()) != ENEMIES || !maverickKnowsAbout(e, me))
						continue;
					const Real d = wingDist(*e->getPosition(), pos);
					if (d >= best)
						continue;
					Bool clear = TRUE;
					for (Int i = 0; i < count && clear; ++i)
						clear = wingDist(*e->getPosition(), rings[i].center) >= sqr(rings[i].radius + 20.0f) &&
						    walkDistSqr(pos, *e->getPosition(), rings[i].center) >= sqr(rings[i].radius);
					if (clear)
					{
						other = e;
						best = d;
					}
				}
				if (other)
				{
					ai->aiAttackObject(other, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
					dodge(u, 4, *other->getPosition(), nullptr, FALSE);
					how = "retarget";
				}
				else
				{
					const Coord3D edge = besideRing(ring, pos, 60.0f);
					ai->aiMoveToPosition(&edge, CMD_FROM_AI);
					dodge(u, 4, edge, nullptr, FALSE);
					how = "wait";
				}
			}
			else
			{
				// Only passing through: round the ring on the near side, then on.
				Real tx = end.x - pos.x, ty = end.y - pos.y;
				const Real len = sqrtf(tx * tx + ty * ty);
				if (len < 1.0f)
					continue;
				tx /= len;
				ty /= len;
				const Real side = (ring.center.x - pos.x) * -ty + (ring.center.y - pos.y) * tx >= 0.0f ? -1.0f : 1.0f;
				Coord3D way = {ring.center.x - ty * side * (ring.radius + 80.0f), ring.center.y + tx * side * (ring.radius + 80.0f), 0.0f};
				way.z = TheTerrainLogic->getGroundHeight(way.x, way.y);
				if (!canWalk(u, way))
					way = besideRing(ring, pos, 60.0f);
				ai->aiMoveToPosition(&way, CMD_FROM_AI);
				dodge(u, 10, way, &end, attackMove || victim);
				how = "round";
			}
		}
		if (TheGlobalData->m_aiTrace)
			printf("GX_MINE_AVOID %u %d %d %s %s %d %d\n", now, me, int(u->getID()), u->getTemplate()->getName().str(), how,
			       int(ring.building), int(ring.suspect));
	}
}

// GeneralsX @feature ClaudeCode 23/12/2026 Janis: China AIs mine their exposed buildings: ones enemies hit lately, or
// near enemies now, out at the edge of the base or a Supply Center out there. Not during a rush, at most four.
void AIPlayer::buyMinesForExposedBuildings(UnsignedInt now)
{
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	if (!TheGameLogic->followsAIRules(AI_RULES_MINE_MEMORY) || !m_player->getSide().startsWith("China") ||
	    now < 240 * second || (isRushAI() && now < 420 * second) || now < m_mineBuyCheck ||
	    (m_mineBoughtAt && now - m_mineBoughtAt < 20 * second))
		return;
	m_mineBuyCheck = now + 3 * second;
	const Int me = m_player->getPlayerIndex();
	Int mined = 0, bestScore = 1;
	Object *best = nullptr;
	const UpgradeTemplate *bestUpgrade = nullptr;
	Real bestOut = 0.0f;
	const UpgradeTemplate *standard = TheUpgradeCenter->findUpgrade("Upgrade_ChinaMines");
	const UpgradeTemplate *emp = TheUpgradeCenter->findUpgrade("Upgrade_ChinaEMPMines");
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || !o->isKindOf(KINDOF_STRUCTURE) || o->isEffectivelyDead() ||
		    o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || o->testStatus(OBJECT_STATUS_SOLD))
			continue;
		// Bought mines turn the button into one for EMP mines, an upgrade of the same field; only the first counts.
		ProductionUpdateInterface *pu = o->getProductionUpdateInterface();
		if ((standard && o->hasUpgrade(standard)) || (emp && o->hasUpgrade(emp)) || (pu && standard && pu->isUpgradeInQueue(standard)))
		{
			++mined;
			continue;
		}
		const CommandSet *set = TheControlBar->findCommandSet(o->getCommandSetString());
		const UpgradeTemplate *mines = nullptr;
		for (Int i = 0; set && standard && i < MAX_COMMANDS_PER_SET && !mines; ++i)
		{
			const CommandButton *button = set->getCommandButton(i);
			if (button && button->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE && button->getUpgradeTemplate() == standard)
				mines = standard;
		}
		if (!mines)
			continue;
		// The upgrade takes the building's production queue for 20 seconds: not while it trains anything.
		if (!pu || pu->getProductionCount() > 0 || pu->canQueueUpgrade(mines) != CANMAKE_OK)
			continue;
		Int score = 0;
		const UnsignedInt *hitAt = o->getBodyModule()->getLastDamageTimestamp();
		const DamageInfo *hit = o->getBodyModule()->getLastDamageInfo();
		const Object *by = hit ? TheGameLogic->findObjectByID(hit->in.m_sourceID) : nullptr;
		if (hitAt && now - *hitAt < 120 * second && by && m_player->getRelationship(by->getTeam()) == ENEMIES)
			score += 2;
		if (m_influence.enemyAt(o->getPosition()->x, o->getPosition()->y) > 0.0f)
			++score;
		const Real out = wingDist(*o->getPosition(), m_baseCenter);
		if (out > sqr(0.6f * m_baseRadius))
			++score;
		if (o->isKindOf(KINDOF_FS_SUPPLY_CENTER))
			++score;
		// Exposed means enemies came to it: at the edge of the base alone is not enough.
		if (score < 2 + (out > sqr(0.6f * m_baseRadius)) + o->isKindOf(KINDOF_FS_SUPPLY_CENTER))
			continue;
		if (score > bestScore || (score == bestScore && best && out > bestOut))
		{
			best = o;
			bestUpgrade = mines;
			bestScore = score;
			bestOut = out;
		}
	}
	if (!best || mined >= 4)
		return;
	const UnsignedInt cash = m_player->getMoney()->countMoney();
	if (cash < UnsignedInt(bestUpgrade->calcCostToBuild(m_player)) + 3000u)
		return;
	if (best->getProductionUpdateInterface()->queueUpgrade(bestUpgrade))
	{
		m_mineBoughtAt = now;
		if (TheGlobalData->m_aiTrace)
			printf("GX_MINE_BUY %u %d %d %s %d %u\n", now, me, int(best->getID()), best->getTemplate()->getName().str(), bestScore, cash);
	}
}

void AIPlayer::endMineClearing()
{
	if (Object *u = TheGameLogic->findObjectByID(m_mineClearer))
		u->clearWeaponSetFlag(WEAPONSET_MINE_CLEARING_DETAIL);
	m_mineClearer = INVALID_ID;
	m_mineClearExit = INVALID_ID;
	m_mineClearBuilding = INVALID_ID;
	m_mineClearRing = -1;
	m_mineClearRounds = 0;
	m_mineClearing = FALSE;
	m_mineClearUntil = 0;
}

// GeneralsX @feature ClaudeCode 23/12/2026 Janis: players clear mines rarely: where a field keeps killing their units
// and their army holds the ground round it. One builder at a time scoops the side of the ring facing it; a GLA worker
// may come out of the own tunnel nearest the mines.
void AIPlayer::clearMines(UnsignedInt now)
{
	// Called every half second by the tactics, on a timer of its own: no frame arithmetic.
	if (!TheGameLogic->followsAIRules(AI_RULES_MINE_CLEARING))
		return;
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	const Int me = m_player->getPlayerIndex();

	if (m_mineClearer != INVALID_ID)
	{
		Object *u = TheGameLogic->findObjectByID(m_mineClearer);
		const Object *building = TheGameLogic->findObjectByID(m_mineClearBuilding);
		const DozerAIInterface *dozer = u && u->getAI() ? u->getAI()->getDozerAIInterface() : nullptr;
		if (!u || u->isEffectivelyDead() || !u->getAI() || now >= m_mineClearUntil ||
		    (dozer && dozer->getCurrentTask() != DOZER_TASK_INVALID) ||
		    (m_mineClearBuilding != INVALID_ID && (!building || building->isEffectivelyDead())))
		{
			if (TheGlobalData->m_aiTrace)
				printf("GX_MINE_CLEAR_END %u %d %d %s\n", now, me, int(m_mineClearer),
				       !u || u->isEffectivelyDead() ? "lost" : now >= m_mineClearUntil ? "timeout" :
				       dozer && dozer->getCurrentTask() != DOZER_TASK_INVALID ? "busy" : "gone");
			endMineClearing();
			return;
		}
		AIUpdateInterface *ai = u->getAI();
		if (u->isContained())
		{
			// In the tunnel network: out at the tunnel by the mines.
			Object *exit = TheGameLogic->findObjectByID(m_mineClearExit);
			if (exit && !exit->isEffectivelyDead() && u->getContainedBy() && u->getContainedBy()->getContain() &&
			    u->getContainedBy()->getContain()->isTunnelContain())
				ai->aiExit(exit, CMD_FROM_AI);
			return;
		}
		if (ai->getEnterTarget())
			return;
		// On foot to the edge of the field first: the clear order looks for hidden mines only near its spot.
		if (!m_mineClearing && wingDist(*u->getPosition(), m_mineClearAt) > sqr(120.0f))
		{
			if (ai->isIdle())
				routeMove(u, m_mineClearAt);
			return;
		}
		if (!m_mineClearing)
		{
			u->setWeaponSetFlag(WEAPONSET_MINE_CLEARING_DETAIL);
			u->setWeaponLock(PRIMARY_WEAPON, LOCKED_TEMPORARILY);
			ai->aiAttackPosition(&m_mineClearAt, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			m_mineClearing = TRUE;
			m_mineClearRounds = 1;
			m_mineClearUntil = max(m_mineClearUntil, now + 45u * second);
			if (TheGlobalData->m_aiTrace)
				printf("GX_MINE_CLEAR_GO %u %d %d %.0f %.0f %.0f mines=%d\n", now, me, int(u->getID()), m_mineClearAt.x, m_mineClearAt.y,
				       sqrtf(wingDist(*u->getPosition(), m_mineClearAt)), minesNearForTrace(m_mineClearAt));
		}
		else if (ai->isIdle() && m_mineClearRounds < 4 && m_mineClearRing >= 0)
		{
			// One mine per order: like a player clicking along the field, a few more orders, each a little further
			// round the ring from the first spot.
			const Coord3D &c = m_minedRings[m_mineClearRing].center;
			const Real turn = (m_mineClearRounds % 2 ? 0.35f : -0.35f) * Real((m_mineClearRounds + 1) / 2);
			const Real dx = m_mineClearAt.x - c.x, dy = m_mineClearAt.y - c.y;
			Coord3D at = {c.x + dx * Cos(turn) - dy * Sin(turn), c.y + dx * Sin(turn) + dy * Cos(turn), 0.0f};
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			++m_mineClearRounds;
			u->setWeaponSetFlag(WEAPONSET_MINE_CLEARING_DETAIL);
			u->setWeaponLock(PRIMARY_WEAPON, LOCKED_TEMPORARILY);
			ai->aiAttackPosition(&at, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			m_mineClearUntil = max(m_mineClearUntil, now + 20u * second);
		}
		else if (ai->isIdle())
		{
			if (m_mineClearRing >= 0 && m_minedRings[m_mineClearRing].seen)
				m_minedRings[m_mineClearRing].clearedAt = now;
			if (TheGlobalData->m_aiTrace)
				printf("GX_MINE_CLEAR_END %u %d %d done mines=%d\n", now, me, int(u->getID()), minesNearForTrace(m_mineClearAt));
			endMineClearing();
		}
		return;
	}
	if (now < m_mineClearCheck)
		return;
	m_mineClearCheck = now + 2u * second;

	// A field that went off twice in two minutes, where no enemy fights and the army is near. Round a building, the
	// building must still stand; a field of no building's (Cluster Mines, or its building is gone) counts too: in test
	// games most fields that kept killing were of that kind.
	const MinedRing *pick = nullptr;
	for (const MinedRing &r : m_minedRings)
	{
		if (!r.seen || r.blasts < 2 || now - r.firstBlast > 120u * second || (r.clearedAt && now - r.clearedAt < 90u * second))
			continue;
		const Object *b = r.building != INVALID_ID ? TheGameLogic->findObjectByID(r.building) : nullptr;
		if (r.building != INVALID_ID && (!b || b->isEffectivelyDead() || b->isKindOf(KINDOF_CAN_ATTACK)))
			continue;
		if (armedValueNear(r.center, r.radius + 300.0f, FALSE) > 300 || armedValueNear(r.center, r.radius + 500.0f, TRUE) < 1200)
			continue;
		if (!pick || r.blasts > pick->blasts)
			pick = &r;
	}
	if (!pick || m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_DOZER), KINDOFMASK_NONE) < 2)
		return;

	// The builder: a free one in reach on foot, or a GLA worker near an own tunnel when one stands by the mines.
	Object *exitTunnel = nullptr;
	Real exitDist = sqr(500.0f);
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->getControllingPlayer() == m_player && !o->isEffectivelyDead() && o->getContain() && o->getContain()->isTunnelContain() &&
		    !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !isSneakAttackTunnel(o) &&
		    wingDist(*o->getPosition(), pick->center) < exitDist && wingDist(*o->getPosition(), pick->center) > sqr(pick->radius + 30.0f))
		{
			exitTunnel = o;
			exitDist = wingDist(*o->getPosition(), pick->center);
		}
	Object *walker = nullptr, *tunneller = nullptr, *entry = nullptr;
	Real walkDist = sqr(1600.0f), tunnelDist = sqr(350.0f);
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || !o->isKindOf(KINDOF_DOZER) || o->isEffectivelyDead() || o->isContained() ||
		    !o->getAI() || !o->getAI()->getDozerAIInterface() ||
		    o->getAI()->getDozerAIInterface()->getCurrentTask() != DOZER_TASK_INVALID)
			continue;
		const Real d = wingDist(*o->getPosition(), pick->center);
		if (d < walkDist && canWalk(o, pick->center))
		{
			walker = o;
			walkDist = d;
		}
		if (!exitTunnel || d < sqr(900.0f))
			continue;
		for (Object *t = TheGameLogic->getFirstObject(); t; t = t->getNextObject())
			if (t != exitTunnel && t->getControllingPlayer() == m_player && !t->isEffectivelyDead() && t->getContain() &&
			    t->getContain()->isTunnelContain() && !t->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
			    wingDist(*t->getPosition(), *o->getPosition()) < tunnelDist)
			{
				tunneller = o;
				entry = t;
				tunnelDist = wingDist(*t->getPosition(), *o->getPosition());
			}
	}
	// Through the tunnel when walking is far, or no one can walk there.
	const Bool viaTunnel = tunneller && (!walker || walkDist > sqr(900.0f));
	Object *u = viaTunnel ? tunneller : walker;
	if (!u)
		return;
	const Coord3D &from = viaTunnel ? *exitTunnel->getPosition() : *u->getPosition();
	Ring ring = {pick->center, pick->radius, pick->building, FALSE};
	m_mineClearAt = besideRing(ring, from, -60.0f);
	m_mineClearer = u->getID();
	m_mineClearBuilding = pick->building;
	m_mineClearRing = Int(pick - m_minedRings);
	m_mineClearExit = viaTunnel ? exitTunnel->getID() : INVALID_ID;
	m_mineClearing = FALSE;
	m_mineClearUntil = now + 90u * second;
	if (viaTunnel)
		u->getAI()->aiEnter(entry, CMD_FROM_AI);
	else
		routeMove(u, m_mineClearAt);
	if (TheGlobalData->m_aiTrace)
		printf("GX_MINE_CLEAR %u %d %d %s %d %s %d %.0f\n", now, me, int(u->getID()), u->getTemplate()->getName().str(),
		       int(pick->building), viaTunnel ? "tunnel" : "walk", pick->blasts, sqrtf(viaTunnel ? tunnelDist : walkDist));
}
