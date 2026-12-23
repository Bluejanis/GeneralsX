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

// AIPlayerNuclearTanks.cpp ///////////////////////////////////////////////////////////////////////
// GeneralsX @feature ClaudeCode 23/12/2026 Janis: the Nuke general's Battlemasters and Overlords explode when they die
// (110 damage within 80, 70 within 100) until Isotope Stability is researched. A tank about to die is worth more
// driven into enemies than sent home: supply trucks and GLA workers die to the blast.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"

using namespace MaverickAI;

static Bool nuclearTank(const Object *o)
{
	const char *name = o->getTemplate()->getName().str();
	return o->isKindOf(KINDOF_VEHICLE) && strncmp(name, "Nuke_China", 10) == 0 &&
	    (strstr(name, "TankBattleMaster") || strstr(name, "TankOverlord"));
}

Bool AIPlayer::isBlastTank(ObjectID id) const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for (Int i = 0; i < 8; ++i)
		if (m_blastTank[i] == id && id != INVALID_ID && now < m_blastUntil[i])
			return TRUE;
	return FALSE;
}

// GeneralsX @feature ClaudeCode 23/12/2026 Janis: the Nuke general's opening is tanks only, which two Supply Centers
// pay for twice over. Not against an air force, which Battlemasters cannot shoot.
Bool AIPlayer::nuclearTankRush()
{
	return TheGameLogic->followsAIRules(AI_RULES_NUCLEAR_TANK_BLAST) && isRushAI() &&
	    m_player->getSide() == "ChinaNukeGeneral" && TheGameLogic->getFrame() < 360u * LOGICFRAMES_PER_SECOND &&
	    !rushIsStalled(m_player) && !rushHasKnownOpponent("AmericaAirForceGeneral");
}

namespace
{
struct BlastCandidate
{
	Object *obj;
	Int side; // 1 enemy, -1 own or allied, 0 other
	Real cost;
};
}

// What a death blast at this spot is worth: enemy units within it, supply trucks and workers twice
// (cheap to the blast, dear to their owner's economy), minus our own and our allies'.
static Real blastValue(const Coord3D &at, const BlastCandidate *around, Int count, const Object *self)
{
	Real value = 0.0f;
	for (Int i = 0; i < count; ++i)
	{
		const BlastCandidate &c = around[i];
		if (c.obj == self || !c.side || wingDist(*c.obj->getPosition(), at) > sqr(100.0f))
			continue;
		if (c.side < 0)
			value -= 1.5f * c.cost;
		else
			value += (c.obj->isKindOf(KINDOF_HARVESTER) || c.obj->isKindOf(KINDOF_DOZER) ? 2.0f : 1.0f) * max(c.cost, 200.0f);
	}
	return value;
}

void AIPlayer::driveNuclearTanks(UnsignedInt now)
{
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	if (!TheGameLogic->followsAIRules(AI_RULES_NUCLEAR_TANK_BLAST) || m_player->getSide() != "ChinaNukeGeneral" ||
	    now / second == (now - second / 2) / second)
		return;
	const UpgradeTemplate *stable = TheUpgradeCenter->findUpgrade("Upgrade_ChinaIsotopeStability");
	if (stable && m_player->hasUpgradeComplete(stable))
		return;
	const Int me = m_player->getPlayerIndex();
	// Where our nuclear tanks already aim: two of them by the same target die in each other's blast.
	Coord3D aimed[32];
	Int numAimed = 0;
	for (Object *tank = TheGameLogic->getFirstObject(); tank; tank = tank->getNextObject())
	{
		if (tank->getControllingPlayer() != m_player || tank->isEffectivelyDead() || tank->isContained() || !nuclearTank(tank))
			continue;
		const Object *goal = tank->getAI() ? tank->getAI()->getGoalObject() : nullptr;
		if (goal && numAimed < 32)
			aimed[numAimed++] = *goal->getPosition();
	}
	for (Object *tank = TheGameLogic->getFirstObject(); tank; tank = tank->getNextObject())
	{
		if (tank->getControllingPlayer() != m_player || tank->isEffectivelyDead() || tank->isContained() || !tank->getAI() ||
		    !nuclearTank(tank) || isBlastTank(tank->getID()))
			continue;
		AIUpdateInterface *ai = tank->getAI();
		const BodyModuleInterface *body = tank->getBodyModule();
		if (!body || body->getMaxHealth() <= 0.0f)
			continue;
		const Real health = body->getHealth() / body->getMaxHealth();
		const Coord3D &at = *tank->getPosition();
		// A Rush tank goes for the dearest group from the start; a Maverick tank once it is losing.
		const Bool seeking = health < 0.3f || isRushAI() || health < 0.6f;
		BlastCandidate around[128];
		Int count = 0;
		Bool enemyNear = FALSE;
		Object *closestOwn = nullptr;
		Real closestOwnSqr = sqr(75.0f);
		for (Object *o = TheGameLogic->getFirstObject(); o && count < 128; o = o->getNextObject())
		{
			if (o == tank || o->isEffectivelyDead() || o->isContained() || o->isKindOf(KINDOF_AIRCRAFT) ||
			    o->isKindOf(KINDOF_PROJECTILE) || wingDist(*o->getPosition(), at) > sqr(550.0f))
				continue;
			const Relationship relation = m_player->getRelationship(o->getTeam());
			const Bool ours = o->getControllingPlayer() == m_player || relation == ALLIES;
			const Bool enemy = relation == ENEMIES && !o->isKindOf(KINDOF_STRUCTURE) && maverickKnowsAbout(o, me);
			if (!ours && !enemy)
				continue;
			if (ours && !o->isKindOf(KINDOF_STRUCTURE) && o->getControllingPlayer() == m_player && nuclearTank(o))
			{
				const Real d = wingDist(*o->getPosition(), at);
				if (d < closestOwnSqr) { closestOwnSqr = d; closestOwn = o; }
			}
			enemyNear = enemyNear || (enemy && wingDist(*o->getPosition(), at) <= sqr(450.0f));
			around[count++] = { o, enemy ? 1 : -1, Real(o->getTemplate()->calcCostToBuild(o->getControllingPlayer())) };
		}
		// Idle tanks stand apart, so that one blast does not set off the next.
		if (!enemyNear)
		{
			if (closestOwn && ai->isIdle())
			{
				const Real dx = at.x - closestOwn->getPosition()->x, dy = at.y - closestOwn->getPosition()->y;
				const Real len = max(1.0f, WWMath::Sqrtf(dx * dx + dy * dy));
				Coord3D away = at;
				away.x += 90.0f * dx / len;
				away.y += 90.0f * dy / len;
				away.z = TheTerrainLogic->getGroundHeight(away.x, away.y);
				ai->aiMoveToPosition(&away, CMD_FROM_AI);
			}
			continue;
		}
		if (!seeking)
			continue;
		Object *best = nullptr;
		Real bestValue = 0.0f, keepValue = -1.0f;
		const Object *current = ai->getGoalObject();
		for (Int i = 0; i < count; ++i)
		{
			Object *e = around[i].obj;
			if (around[i].side <= 0 || wingDist(*e->getPosition(), at) > sqr(450.0f))
				continue;
			Real value = blastValue(*e->getPosition(), around, count, tank);
			if (health >= 0.3f)
				for (Int a = 0; a < numAimed; ++a)
					if (e != current && wingDist(aimed[a], *e->getPosition()) < sqr(100.0f))
						value *= 0.5f;
			if (e == current)
				keepValue = value;
			if (value > bestValue)
			{
				bestValue = value;
				best = e;
			}
		}
		if (!best || bestValue < 300.0f)
			continue;
		if (health < 0.3f)
		{
			// About to die: drive into the group rather than home.
			Int slot = 0;
			for (Int i = 0; i < 8; ++i)
				if (now >= m_blastUntil[i]) { slot = i; break; }
			m_blastTank[slot] = tank->getID();
			m_blastUntil[slot] = now + 12 * second;
			Coord3D spot = *best->getPosition();
			ai->aiMoveToPosition(&spot, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_NUKE_BLAST %u %d %d %.0f %.0f %.0f\n", now, me, int(tank->getID()), bestValue, spot.x, spot.y);
		}
		else if (best != current && keepValue < 0.8f * bestValue && (ai->isIdle() || ai->isAttacking() || current))
		{
			// Still fighting: shoot at the dearest group and close in on it.
			ai->aiAttackObject(best, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			if (numAimed < 32)
				aimed[numAimed++] = *best->getPosition();
			if (TheGlobalData->m_aiTrace)
				printf("GX_NUKE_SEEK %u %d %d %.0f %.0f\n", now, me, int(tank->getID()), bestValue, health);
		}
	}
}
