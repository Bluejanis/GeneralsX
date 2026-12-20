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

// AIPlayerBattleBus.cpp ////////////////////////////////////////////////////////////////////////
// GeneralsX @feature ClaudeCode 20/12/2026 Janis: a Battle Bus full of rocket soldiers is a strong late
// unit for GLA. Its eight passengers fire from inside, and a wrecked bus fights on as a bunker. The AI
// never built one before. Late in the game, with money to spare, GLA builds two (three when rich) and
// fills them with Tunnel Defenders it trains for the purpose. Nothing here keeps state.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"

using namespace MaverickAI;

namespace
{
Bool isBattleBus(const Object *o)
{
	return strstr(o->getTemplate()->getName().str(), "BattleBus") != nullptr;
}

Bool isRocketSoldier(const Object *o)
{
	return strstr(o->getTemplate()->getName().str(), "TunnelDefender") != nullptr;
}
}

// A bus that fills itself here: the generic transport loading leaves it alone, so it waits for rocket soldiers.
Bool AIPlayer::loadsOwnBus(const Object *unit) const
{
	return TheGameLogic->followsAIRules(AI_RULES_BATTLE_BUSES) && m_player->getSide().startsWith("GLA") && isBattleBus(unit);
}

void AIPlayer::doBattleBuses()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_BATTLE_BUSES) || !m_baseCenterSet || !m_player->getSide().startsWith("GLA"))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	if (now < 600 * second || (now + 11 * m_player->getPlayerIndex()) % (5 * second) != 0)
		return;
	const Int me = m_player->getPlayerIndex();
	const Int money = m_player->getMoney()->countMoney();

	Object *buses[4];
	Int numBuses = 0;
	Int seatsFree = 0;
	Int freeRockets = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			continue;
		if (isBattleBus(o) && o->getContain())
		{
			const ContainModuleInterface *contain = o->getContain();
			if (numBuses < 4)
				buses[numBuses++] = o;
			seatsFree += max(0, contain->getContainMax() - Int(contain->getContainCount()));
		}
		else if (isRocketSoldier(o) && !o->isContained())
			++freeRockets;
	}

	Int queued = 0;
	const Int wanted = money >= 6000 ? 3 : 2;
	if (numBuses < wanted && money >= 2500)
	{
		const ThingTemplate *bus = buildableUnit("BattleBus", &queued);
		if (bus && !queued && queueMaverickDefaultTeamUnit(bus, FALSE) && TheGlobalData->m_aiTrace)
			printf("GX_BUS_TRAIN %u %d\n", now, me);
	}
	queued = 0;
	if (seatsFree > freeRockets && money >= 600)
	{
		const ThingTemplate *rocket = buildableUnit("TunnelDefender", &queued);
		if (rocket && queued < 2)
			queueMaverickDefaultTeamUnit(rocket, FALSE);
	}

	// Rocket soldiers and, if he rides, Kell climb into the nearest bus with a free seat. A bus far from home
	// is fighting: it takes whoever is near, the others wait for it.
	for (Object *o = TheGameLogic->getFirstObject(); o && numBuses > 0; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || o->isContained() || !o->getAI() ||
		    !isRocketSoldier(o) || o->getAI()->isAttacking())
			continue;
		Object *seat = nullptr;
		Real seatDist = 0.0f;
		for (Int b = 0; b < numBuses; ++b)
		{
			ContainModuleInterface *contain = buses[b]->getContain();
			const Real d = wingDist(*buses[b]->getPosition(), *o->getPosition());
			if (Int(contain->getContainCount()) >= contain->getContainMax() || !contain->isValidContainerFor(o, true) ||
			    d > sqr(900.0f) || (seat && d >= seatDist))
				continue;
			seat = buses[b];
			seatDist = d;
		}
		if (!seat || o->getAI()->getGoalObject() == seat)
			continue;
		o->getAI()->aiEnter(seat, CMD_FROM_AI);
		if (TheGlobalData->m_aiTrace)
			printf("GX_BUS_BOARD %u %d %d %s %d\n", now, me, int(o->getID()), o->getTemplate()->getName().str(), int(seat->getID()));
	}
}

// GeneralsX @feature ClaudeCode 20/12/2026 Janis: a vehicle a GLA salvager destroys leaves a crate that upgrades
// the GLA vehicle driving over it. After a fight an idle GLA vehicle near a crate fetches it, one per crate.
void AIPlayer::doSalvage()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_SALVAGE_CRATES) || !m_baseCenterSet || !m_player->getSide().startsWith("GLA"))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if ((now + 7 * m_player->getPlayerIndex()) % LOGICFRAMES_PER_SECOND != 0)
		return;
	const Int me = m_player->getPlayerIndex();
	Object *crates[16];
	Int numCrates = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o && numCrates < 16; o = o->getNextObject())
		// A salvage crate is no KINDOF_CRATE and counts as dead (so the mouse cannot select it): found by name.
		if (!o->isDestroyed() && strstr(o->getTemplate()->getName().str(), "SalvageCrate"))
			crates[numCrates++] = o;
	if (numCrates == 0)
		return;
	Object *fetcher[16] = {};
	Real fetchDist[16];
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || o->isContained() || !o->getAI() ||
		    !o->isKindOf(KINDOF_SALVAGER) || !o->isKindOf(KINDOF_VEHICLE) || o->isKindOf(KINDOF_AIRCRAFT) ||
		    o->isKindOf(KINDOF_DOZER) || o->isKindOf(KINDOF_HARVESTER))
			continue;
		AIUpdateInterface *ai = o->getAI();
		for (Int c = 0; c < numCrates; ++c)
		{
			const Real d = wingDist(*crates[c]->getPosition(), *o->getPosition());
			// One already on its way there keeps it.
			if (ai->isMoving() && d < sqr(400.0f) && wingDist(*ai->getGoalPosition(), *crates[c]->getPosition()) < sqr(30.0f))
			{
				fetcher[c] = o;
				fetchDist[c] = -1.0f;
				continue;
			}
			if (!ai->isIdle() || d > sqr(400.0f) || (fetcher[c] && d >= fetchDist[c]))
				continue;
			fetcher[c] = o;
			fetchDist[c] = d;
		}
	}
	for (Int c = 0; c < numCrates; ++c)
	{
		if (!fetcher[c] || fetchDist[c] < 0.0f)
			continue;
		Coord3D at = *crates[c]->getPosition();
		fetcher[c]->getAI()->aiMoveToPosition(&at, CMD_FROM_AI);
		if (TheGlobalData->m_aiTrace)
			printf("GX_SALVAGE %u %d %d %s %.0f %.0f\n", now, me, int(fetcher[c]->getID()), fetcher[c]->getTemplate()->getName().str(), at.x, at.y);
	}
}
