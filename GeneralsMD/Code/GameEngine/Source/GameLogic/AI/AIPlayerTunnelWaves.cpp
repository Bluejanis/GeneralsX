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

// AIPlayerTunnelWaves.cpp ////////////////////////////////////////////////////////////////////////
// GeneralsX @feature ClaudeCode 23/12/2026 Janis: GLA players move their army across the map through tunnels. Where the
// enemy base is far, the AI digs a forward tunnel on the way there, short of the enemy's base and away from what it
// knows of the enemy; an attack wave then goes into the network at home and comes out at the forward tunnel instead
// of walking the whole way.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"
#include "Common/TunnelTracker.h"

using namespace MaverickAI;

namespace
{
Bool usableTunnel(const Object *o, const Player *player)
{
	return o && o->getControllingPlayer() == player && !o->isEffectivelyDead() && o->isKindOf(KINDOF_STRUCTURE) &&
	       o->getContain() && o->getContain()->isTunnelContain() && !isSneakAttackTunnel(o) && wingFinished(o);
}
}

Bool AIPlayer::wantsTunnelWaves() const
{
	return TheGameLogic->followsAIRules(AI_RULES_TUNNEL_WAVES) && m_baseCenterSet && m_player->getSide().startsWith("GLA") &&
	       (isMaverickAI() || isRushAI());
}

void AIPlayer::digForwardTunnel(UnsignedInt now)
{
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	// Called every half second by the tactics, on a timer of its own: no frame arithmetic.
	if (!wantsTunnelWaves() || now < 240u * second || TheGameLogic->isNoRushActive())
		return;
	const Int me = m_player->getPlayerIndex();

	Object *forward = TheGameLogic->findObjectByID(m_forwardTunnel);
	if (m_forwardTunnel != INVALID_ID && (!forward || forward->isEffectivelyDead()))
	{
		if (TheGlobalData->m_aiTrace)
			printf("GX_FORWARD_TUNNEL_LOST %u %d %d\n", now, me, int(m_forwardTunnel));
		m_forwardTunnel = INVALID_ID;
		m_forwardNext = now + 120u * second;
		return;
	}

	// The worker on its way: dig on arrival.
	if (m_forwardWorker != INVALID_ID)
	{
		Object *w = TheGameLogic->findObjectByID(m_forwardWorker);
		if (!w || w->isEffectivelyDead() || !w->getAI() || now >= m_forwardGiveUp)
		{
			if (TheGlobalData->m_aiTrace)
				printf("GX_FORWARD_TUNNEL_FAIL %u %d %s\n", now, me, !w || w->isEffectivelyDead() ? "worker" : "late");
			m_forwardWorker = INVALID_ID;
			m_forwardNext = now + 120u * second;
			return;
		}
		if (wingDist(*w->getPosition(), m_forwardSpot) > sqr(160.0f))
		{
			if (w->getAI()->isIdle())
				routeMove(w, m_forwardSpot);
			return;
		}
		const ThingTemplate *tunnel = tunnelTemplateOf(w);
		if (!tunnel || !digTunnelNear(w, tunnel, m_forwardSpot, 0.0f, 240.0f))
			return;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == m_player && o->isKindOf(KINDOF_STRUCTURE) && o->getContain() &&
			    o->getContain()->isTunnelContain() && !o->isEffectivelyDead() && wingDist(*o->getPosition(), m_forwardSpot) < sqr(300.0f) &&
			    o->getID() > m_forwardTunnel)
				m_forwardTunnel = o->getID();
		m_forwardWorker = INVALID_ID;
		if (TheGlobalData->m_aiTrace)
			printf("GX_FORWARD_TUNNEL_DIG %u %d %d %.0f %.0f\n", now, me, int(m_forwardTunnel), m_forwardSpot.x, m_forwardSpot.y);
		return;
	}
	if (forward || now < m_forwardNext || now < m_forwardCheck)
		return;
	m_forwardCheck = now + 10u * second;

	// Only where the enemy base is far.
	Player *enemy = getAiEnemy();
	Coord3D start;
	if (!enemy || !maverickStartPositionLoc(enemy->getMpStartIndex(), &start))
		return;
	const Real dx = m_baseCenter.x - start.x, dy = m_baseCenter.y - start.y;
	const Real dist = sqrtf(dx * dx + dy * dy);
	if (dist < 2000.0f)
		return;
	// A tunnel of ours there already (one dug for the Sneak Attack's raid or beside an ally) serves.
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (usableTunnel(o, m_player) && !isInOwnBase(o->getPosition()) && wingDist(*o->getPosition(), start) < sqr(1500.0f))
		{
			m_forwardTunnel = o->getID();
			return;
		}
	Object *home = nullptr;
	for (Object *o = TheGameLogic->getFirstObject(); o && !home; o = o->getNextObject())
		if (usableTunnel(o, m_player) && isInOwnBase(o->getPosition()))
			home = o;
	Object *worker = home ? findDozer(&m_baseCenter) : nullptr;
	const ThingTemplate *tunnel = worker ? tunnelTemplateOf(worker) : nullptr;
	if (!tunnel || m_player->getMoney()->countMoney() < tunnel->calcCostToBuild(m_player) + 1000)
		return;
	Int workers = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		workers += o->getControllingPlayer() == m_player && o->isKindOf(KINDOF_DOZER) && !o->isEffectivelyDead();
	if (workers < 3)
		return;

	// On the way, 1000 to 1400 short of their base, a little to either side; nothing of theirs known near.
	const Real ux = dx / dist, uy = dy / dist;
	for (Real back = 1000.0f; back <= 1400.0f; back += 200.0f)
		for (Real side : {0.0f, 300.0f, -300.0f})
		{
			Coord3D at = {start.x + ux * back - uy * side, start.y + uy * back + ux * side, 0.0f};
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			if (armedValueNear(at, 650.0f, FALSE) > 0 || m_influence.enemyAt(at.x, at.y) > 0.5f ||
			    !TheAI->pathfinder()->clientSafeQuickDoesPathExist(worker->getAI()->getLocomotorSet(), worker->getPosition(), &at))
				continue;
			Bool seen = FALSE;
			for (Object *o = TheGameLogic->getFirstObject(); o && !seen; o = o->getNextObject())
				seen = o->isKindOf(KINDOF_STRUCTURE) && !o->isEffectivelyDead() && m_player->getRelationship(o->getTeam()) == ENEMIES &&
				       maverickKnowsAbout(o, me) && wingDist(*o->getPosition(), at) < sqr(500.0f);
			if (seen)
				continue;
			m_forwardSpot = at;
			m_forwardWorker = worker->getID();
			m_forwardGiveUp = now + 90u * second;
			routeMove(worker, at);
			if (TheGlobalData->m_aiTrace)
				printf("GX_FORWARD_TUNNEL_GO %u %d %d %.0f %.0f\n", now, me, int(worker->getID()), at.x, at.y);
			return;
		}
}

// A wave unit whose target is far nearer the forward tunnel goes in by the home tunnel near it.
Bool AIPlayer::sendThroughTunnel(Object *unit, const Coord3D &dest)
{
	if (!wantsTunnelWaves())
		return FALSE;
	Object *forward = TheGameLogic->findObjectByID(m_forwardTunnel);
	TunnelTracker *network = m_player->getTunnelSystem();
	if (!usableTunnel(forward, m_player) || !network || !network->isValidContainerFor(unit, TRUE) || unit->isKindOf(KINDOF_DOZER))
		return FALSE;
	const Coord3D &pos = *unit->getPosition();
	if (wingDist(pos, dest) < sqr(sqrtf(wingDist(*forward->getPosition(), dest)) + 1200.0f))
		return FALSE;
	// The exit must not be a fight we are losing.
	if (armedValueNear(*forward->getPosition(), 450.0f, FALSE) > armedValueNear(*forward->getPosition(), 450.0f, TRUE) + 600)
		return FALSE;
	Object *entry = nullptr;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o != forward && usableTunnel(o, m_player) && wingDist(*o->getPosition(), pos) < sqr(500.0f) &&
		    (!entry || wingDist(*o->getPosition(), pos) < wingDist(*entry->getPosition(), pos)))
			entry = o;
	if (!entry)
		return FALSE;
	Int slot = -1;
	Int riding = 0;
	for (Int i = 0; i < 24; ++i)
	{
		if (m_tunnelRide[i].unit == INVALID_ID)
		{
			if (slot < 0)
				slot = i;
		}
		else
			++riding;
	}
	if (slot < 0 || Int(network->getContainCount()) + riding >= network->getContainMax())
		return FALSE;
	m_tunnelRide[slot] = {unit->getID(), forward->getID(), entry->getID(), dest, TheGameLogic->getFrame() + 60u * LOGICFRAMES_PER_SECOND};
	unit->getAI()->aiEnter(entry, CMD_FROM_AI);
	return TRUE;
}

// Riders come out at the forward tunnel and go on to the wave's target.
void AIPlayer::driveTunnelRides(UnsignedInt now)
{
	if (!TheGameLogic->followsAIRules(AI_RULES_TUNNEL_WAVES))
		return;
	Int sent = 0, out = 0;
	for (TunnelRide &r : m_tunnelRide)
	{
		if (r.unit == INVALID_ID)
			continue;
		Object *u = TheGameLogic->findObjectByID(r.unit);
		Object *exit = TheGameLogic->findObjectByID(r.exit);
		if (!u || u->isEffectivelyDead() || !u->getAI() || now >= r.until)
		{
			r = TunnelRide();
			continue;
		}
		if (u->isContained())
		{
			if (!exit || exit->isEffectivelyDead())
			{
				// The forward tunnel fell: out where it went in, and on foot from there.
				Object *entry = TheGameLogic->findObjectByID(r.entry);
				if (entry && !entry->isEffectivelyDead())
				{
					u->getAI()->aiExit(entry, CMD_FROM_AI);
					r.exit = r.entry;
				}
				else
					r = TunnelRide();
				continue;
			}
			u->getAI()->aiExit(exit, CMD_FROM_AI);
			++sent;
			continue;
		}
		// Out of the network (or never got in): on to the target.
		if (!u->getAI()->getEnterTarget())
		{
			u->getAI()->aiAttackMoveToPosition(&r.dest, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			r = TunnelRide();
			++out;
		}
	}
	if (TheGlobalData->m_aiTrace && (sent || out))
		printf("GX_TUNNEL_RIDE %u %d %d %d\n", now, m_player->getPlayerIndex(), sent, out);
}
