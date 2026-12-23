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

// AIPlayerHiddenTunnel.cpp ///////////////////////////////////////////////////////////////////////
// GeneralsX @feature ClaudeCode 23/12/2026 Janis: a GLA rush digs a tunnel hidden beside the enemy base and attacks out
// of it. A worker walks round the known defences to a quiet spot on the flank, away from the enemy's buildings and off
// the line between the bases; the army waits in the network at home and comes out at once when the tunnel opens. From
// there the Sneak Attack's raid and its reinforcement waves take over.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"

using namespace MaverickAI;

namespace
{
Bool isOwnTunnel(const Object *o, const Player *player)
{
	return o->getControllingPlayer() == player && !o->isEffectivelyDead() && o->isKindOf(KINDOF_STRUCTURE) && o->getContain() &&
	       o->getContain()->isTunnelContain() && !isSneakAttackTunnel(o);
}
}

Bool AIPlayer::isHiddenTunnel(const Object *o) const
{
	return o && m_hiddenTunnel != INVALID_ID && o->getID() == m_hiddenTunnel;
}

// While the hidden tunnel is being dug, the army waits in the network.
Bool AIPlayer::hiddenTunnelDigging() const
{
	if (!TheGameLogic->followsAIRules(AI_RULES_HIDDEN_TUNNEL) || m_hiddenUsed)
		return FALSE;
	// Loaded only once the tunnel is dug: a worker still walking may never arrive, and the army would wait for nothing.
	const Object *t = TheGameLogic->findObjectByID(m_hiddenTunnel);
	return t && !t->isEffectivelyDead();
}

void AIPlayer::digHiddenTunnel(UnsignedInt now)
{
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	if (!TheGameLogic->followsAIRules(AI_RULES_HIDDEN_TUNNEL) || !isRushAI() || !m_baseCenterSet ||
	    !m_player->getSide().startsWith("GLA") || now % second != 0 || TheGameLogic->isNoRushActive())
		return;
	const Int me = m_player->getPlayerIndex();

	// A dug tunnel: used once it opens; lost, another may follow later.
	if (m_hiddenTunnel != INVALID_ID)
	{
		const Object *t = TheGameLogic->findObjectByID(m_hiddenTunnel);
		if (!t || t->isEffectivelyDead())
		{
			if (TheGlobalData->m_aiTrace)
				printf("GX_HIDDEN_TUNNEL_LOST %u %d %d\n", now, me, int(m_hiddenTunnel));
			m_hiddenTunnel = INVALID_ID;
			m_hiddenWorker = INVALID_ID;
			m_hiddenUsed = FALSE;
			m_hiddenNext = now + 180u * second;
		}
		return;
	}

	// The worker on its way: dig on arrival, or give up when it dies or is stuck.
	if (m_hiddenWorker != INVALID_ID)
	{
		Object *w = TheGameLogic->findObjectByID(m_hiddenWorker);
		if (!w || w->isEffectivelyDead() || !w->getAI() || now >= m_hiddenGiveUp)
		{
			if (TheGlobalData->m_aiTrace)
				printf("GX_HIDDEN_TUNNEL_FAIL %u %d %s\n", now, me, !w || w->isEffectivelyDead() ? "worker" : "late");
			if (w && !w->isEffectivelyDead() && w->getAI())
				w->getAI()->aiMoveToPosition(&m_baseCenter, CMD_FROM_AI);
			m_hiddenWorker = INVALID_ID;
			m_hiddenNext = now + 240u * second;
			return;
		}
		if (wingDist(*w->getPosition(), m_hiddenSpot) > sqr(160.0f))
		{
			if (w->getAI()->isIdle())
				routeMove(w, m_hiddenSpot);
			return;
		}
		const ThingTemplate *tunnel = tunnelTemplateOf(w);
		if (!tunnel || !digTunnelNear(w, tunnel, m_hiddenSpot, 0.0f, 210.0f))
			return;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (isOwnTunnel(o, m_player) && wingDist(*o->getPosition(), m_hiddenSpot) < sqr(260.0f) && o->getID() > m_hiddenTunnel)
				m_hiddenTunnel = o->getID();
		if (TheGlobalData->m_aiTrace)
			printf("GX_HIDDEN_TUNNEL_DIG %u %d %d %d %.0f %.0f\n", now, me, int(w->getID()), int(m_hiddenTunnel), m_hiddenSpot.x, m_hiddenSpot.y);
		return;
	}

	if (now < m_hiddenNext || now < 75u * second || now > 600u * second || m_hiddenTries >= 2)
		return;

	// A tunnel at home to go in by, and money for the hidden one.
	Object *home = nullptr;
	Int workers = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() == m_player && o->isKindOf(KINDOF_DOZER) && !o->isEffectivelyDead())
			++workers;
		if (isOwnTunnel(o, m_player) && isInOwnBase(o->getPosition()) &&
		    (!home || wingDist(*o->getPosition(), m_baseCenter) < wingDist(*home->getPosition(), m_baseCenter)))
			home = o;
	}
	Object *worker = findDozer(&m_baseCenter);
	const ThingTemplate *tunnel = worker ? tunnelTemplateOf(worker) : nullptr;
	if (!tunnel || workers < 3)
		return;
	const Int cost = tunnel->calcCostToBuild(m_player);
	if (!home)
	{
		// Dug toward the enemy, just inside the base.
		Player *enemy = getAiEnemy();
		Coord3D toward = m_baseCenter;
		if (enemy)
			maverickStartPositionLoc(enemy->getMpStartIndex(), &toward);
		const Coord3D spot = maverickComputeOffsetToward(m_baseCenter, toward, 180.0f);
		if (m_player->getMoney()->countMoney() >= 2 * cost && digTunnelNear(worker, tunnel, spot, 0.0f, 240.0f) && TheGlobalData->m_aiTrace)
			printf("GX_HIDDEN_TUNNEL_HOME %u %d\n", now, me);
		return;
	}
	if (!wingFinished(home) || m_player->getMoney()->countMoney() < cost)
		return;

	// The spot: on the enemy base's flank, 550 to 850 from its start, away from what we know of it.
	Player *enemy = getAiEnemy();
	Coord3D start;
	if (!enemy || !maverickStartPositionLoc(enemy->getMpStartIndex(), &start))
		return;
	const Real ax = m_baseCenter.x - start.x, ay = m_baseCenter.y - start.y;
	const Real alen = sqrtf(ax * ax + ay * ay);
	// A neighbour close by is reached on foot.
	if (alen < 900.0f)
		return;
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	Coord3D best{};
	Real bestScore = -1.0e9f;
	for (Real r = 550.0f; r <= 850.0f; r += 150.0f)
		for (Int step = 0; step < 16; ++step)
		{
			const Real a = step * PI / 8.0f;
			Coord3D at = {start.x + r * Cos(a), start.y + r * Sin(a), 0.0f};
			if (at.x < extent.lo.x + 80.0f || at.x > extent.hi.x - 80.0f || at.y < extent.lo.y + 80.0f || at.y > extent.hi.y - 80.0f)
				continue;
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			if (armedValueNear(at, 500.0f, FALSE) > 0 || !TheAI->pathfinder()->clientSafeQuickDoesPathExist(
			        worker->getAI()->getLocomotorSet(), worker->getPosition(), &at))
				continue;
			Real nearestBuilding = 1.0e9f;
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				if (o->isKindOf(KINDOF_STRUCTURE) && !o->isEffectivelyDead() && m_player->getRelationship(o->getTeam()) == ENEMIES &&
				    maverickKnowsAbout(o, me))
					nearestBuilding = min(nearestBuilding, wingDist(*o->getPosition(), at));
			if (nearestBuilding < sqr(300.0f))
				continue;
			// Not beside another enemy's base: on a crowded map the flank of one is the front of the next.
			Bool crowded = FALSE;
			for (Int i = 0; i < ThePlayerList->getPlayerCount() && !crowded; ++i)
			{
				Player *p = ThePlayerList->getNthPlayer(i);
				Coord3D other;
				crowded = p && p != enemy && p->isPlayerActive() && p->getDefaultTeam() &&
				          m_player->getRelationship(p->getDefaultTeam()) == ENEMIES &&
				          maverickStartPositionLoc(p->getMpStartIndex(), &other) && wingDist(other, at) < sqr(900.0f);
			}
			if (crowded)
				continue;
			// Facing us is where their army stands and looks; the flank is quiet.
			const Real facing = ((at.x - start.x) * ax + (at.y - start.y) * ay) / (r * alen);
			const Real score = -fabsf(facing) * 2.0f + min(sqrtf(nearestBuilding), 600.0f) / 600.0f;
			if (score > bestScore)
			{
				bestScore = score;
				best = at;
			}
		}
	if (bestScore <= -1.0e9f)
		return;
	m_hiddenSpot = best;
	m_hiddenWorker = worker->getID();
	m_hiddenGiveUp = now + 120u * second;
	++m_hiddenTries;
	routeMove(worker, best);
	if (TheGlobalData->m_aiTrace)
		printf("GX_HIDDEN_TUNNEL_GO %u %d %d %d %.0f %.0f\n", now, me, int(worker->getID()), enemy->getPlayerIndex(), best.x, best.y);
}
