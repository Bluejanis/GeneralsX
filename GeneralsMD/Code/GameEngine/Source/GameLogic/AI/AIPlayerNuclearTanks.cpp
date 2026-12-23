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
	for (Object *tank = TheGameLogic->getFirstObject(); tank; tank = tank->getNextObject())
	{
		if (tank->getControllingPlayer() != m_player || tank->isEffectivelyDead() || tank->isContained() || !tank->getAI() ||
		    !nuclearTank(tank) || isBlastTank(tank->getID()))
			continue;
		const BodyModuleInterface *body = tank->getBodyModule();
		if (!body || body->getHealth() >= 0.3f * body->getMaxHealth())
			continue;
		// The blast spot: where the enemy worth most stands within the blast, and none of ours or our allies'.
		const Coord3D &at = *tank->getPosition();
		Real best = 500.0f;
		Coord3D spot{};
		Bool found = FALSE;
		for (Object *e = TheGameLogic->getFirstObject(); e; e = e->getNextObject())
		{
			if (e->isEffectivelyDead() || e->isContained() || e->isKindOf(KINDOF_STRUCTURE) || e->isKindOf(KINDOF_AIRCRAFT) ||
			    m_player->getRelationship(e->getTeam()) != ENEMIES || wingDist(*e->getPosition(), at) > sqr(450.0f) ||
			    !maverickKnowsAbout(e, me))
				continue;
			Real value = 0.0f;
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				if (o == tank || o->isEffectivelyDead() || o->isContained() || o->isKindOf(KINDOF_AIRCRAFT) ||
				    wingDist(*o->getPosition(), *e->getPosition()) > sqr(100.0f))
					continue;
				const Real cost = Real(o->getTemplate()->calcCostToBuild(o->getControllingPlayer()));
				const Relationship relation = m_player->getRelationship(o->getTeam());
				if (o->getControllingPlayer() == m_player || relation == ALLIES)
					value -= 1.5f * cost;
				else if (relation == ENEMIES && !o->isKindOf(KINDOF_STRUCTURE))
					// Workers and supply trucks are cheap to the blast and dear to their owner's economy.
					value += (o->isKindOf(KINDOF_HARVESTER) || o->isKindOf(KINDOF_DOZER) ? 2.0f : 1.0f) * max(cost, 200.0f);
			}
			if (value > best)
			{
				best = value;
				spot = *e->getPosition();
				found = TRUE;
			}
		}
		if (!found)
			continue;
		Int slot = 0;
		for (Int i = 0; i < 8; ++i)
			if (now >= m_blastUntil[i]) { slot = i; break; }
		m_blastTank[slot] = tank->getID();
		m_blastUntil[slot] = now + 12 * second;
		tank->getAI()->aiMoveToPosition(&spot, CMD_FROM_AI);
		if (TheGlobalData->m_aiTrace)
			printf("GX_NUKE_BLAST %u %d %d %.0f %.0f %.0f\n", now, me, int(tank->getID()), best, spot.x, spot.y);
	}
}
