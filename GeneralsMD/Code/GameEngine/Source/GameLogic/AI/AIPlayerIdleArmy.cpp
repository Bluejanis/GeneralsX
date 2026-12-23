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

// AIPlayerIdleArmy.cpp /////////////////////////////////////////////////////////////////////////
// GeneralsX @feature ClaudeCode 23/12/2026 Janis: China's army of 26 units sat idle in its base while fights went on.
// Healthy idle units at home join the nearest fight of ours or an ally that help can still win; otherwise they wait
// at the front of the base, behind its defences, where the next wave or defence finds them sooner.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"

using namespace MaverickAI;

void AIPlayer::useIdleArmy(const TacticsScan &scan)
{
	const UnsignedInt now = scan.now;
	const UnsignedInt period = 2 * LOGICFRAMES_PER_SECOND;
	if (!scan.adaptive || !TheGameLogic->followsAIRules(AI_RULES_ARMY_NEVER_IDLE) || TheGameLogic->isNoRushActive() ||
	    !m_baseCenterSet || now / period == (now - LOGICFRAMES_PER_SECOND / 2) / period)
		return;
	const Int me = scan.me;
	// From the home-defence rule on, whatever is at home goes for a fight in the base, damaged or not.
	const Bool allDefend = TheGameLogic->followsAIRules(AI_RULES_HOME_DEFENDS_ALL);
	const Real homeFightSqr = sqr(m_baseRadius * 2.5f);

	// The waiting units: healthy, idle, at home and not kept for a job.
	Object *idle[48];
	Bool fit[48];
	Int idleCount = 0;
	Real idlePower = 0.0f;
	const Real homeSqr = sqr(m_baseRadius * 2.0f);
	for (Object *o = TheGameLogic->getFirstObject(); o && idleCount < 48; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || o->isContained() || !o->getAI() ||
		    !o->getAI()->isIdle() || o->isKindOf(KINDOF_STRUCTURE) || o->isKindOf(KINDOF_AIRCRAFT) ||
		    o->isKindOf(KINDOF_DOZER) || o->isKindOf(KINDOF_HARVESTER) || o->isKindOf(KINDOF_DRONE) ||
		    !o->isKindOf(KINDOF_CAN_ATTACK) || maverickIsBound(o) || wingDist(*o->getPosition(), m_baseCenter) > homeSqr ||
		    maverickInTeamArray(o->getTeam(), scan.assemblingTeams, scan.numAssembling))
			continue;
		const ObjectID id = o->getID();
		if (id == m_capturerID || id == m_hijackerID || id == m_scoutID[0] || id == m_scoutID[1] || isOilCapturer(id) ||
		    activeCaptureTarget(o) != INVALID_ID || wingGuardAssigned(id) || reservedTechnicalSafety(id))
			continue;
		const BodyModuleInterface *body = o->getBodyModule();
		const Real hp = body && body->getMaxHealth() > 0 ? WWMath::Div_Safe(body->getHealth(), body->getMaxHealth(), 1.0f) : 1.0f;
		if (hp < (allDefend ? 0.3f : 0.7f))
			continue;
		fit[idleCount] = hp >= 0.7f;
		idle[idleCount++] = o;
		if (maverickGroundReach(o) > 0.0f && hp >= 0.7f)
			idlePower += Real(o->getTemplate()->calcCostToBuild(m_player)) * hp;
	}
	if (idleCount == 0)
		return;

	// Fights: ours or an ally's units and defences shooting at something, nearest to home first.
	Coord3D fight{};
	Real fightSqr = sqr(2400.0f), fightTheirs = 0.0f;
	Bool haveFight = FALSE;
	Coord3D seen[16];
	Int seenCount = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o && seenCount < 16; o = o->getNextObject())
	{
		const Player *owner = o->getControllingPlayer();
		if (!owner || o->isEffectivelyDead() || o->isContained() || !o->getAI() || o->isKindOf(KINDOF_AIRCRAFT))
			continue;
		const Object *victim = o->getAI()->getCurrentVictim();
		const Coord3D *spot = nullptr;
		if (owner == m_player || m_player->getRelationship(o->getTeam()) == ALLIES)
		{
			if (victim && !victim->isKindOf(KINDOF_AIRCRAFT) && m_player->getRelationship(victim->getTeam()) == ENEMIES)
				spot = victim->getPosition();
		}
		// A raider shooting at our base, even where nothing of ours shoots back.
		else if (allDefend && victim && victim->getControllingPlayer() == m_player && m_player->getRelationship(o->getTeam()) == ENEMIES &&
		         wingDist(*o->getPosition(), m_baseCenter) <= homeFightSqr && maverickKnowsAbout(o, me))
			spot = o->getPosition();
		if (!spot)
			continue;
		const Coord3D &pos = *spot;
		Bool known = FALSE;
		for (Int i = 0; i < seenCount && !known; ++i)
			known = wingDist(seen[i], pos) < sqr(350.0f);
		if (known)
			continue;
		seen[seenCount++] = pos;
		const Real d = wingDist(pos, m_baseCenter);
		if (d >= fightSqr)
			continue;
		Real ours, theirs;
		localGroundPower(m_player, pos, 600.0f, &ours, &theirs);
		// Lost already even with our help, or nothing there that needs us. The base itself is always defended.
		const Bool home = allDefend && d <= homeFightSqr;
		if (theirs <= 0.0f || (!home && ours + idlePower < theirs * 0.9f))
			continue;
		// A unit or two crossing the map only trickles in; near home every unit counts.
		if (d > sqr(m_baseRadius * 3.0f) && idlePower < max(2500.0f, theirs * 0.25f))
			continue;
		fight = pos;
		fightSqr = d;
		fightTheirs = theirs;
		haveFight = TRUE;
	}
	if (haveFight)
	{
		const Bool homeFight = allDefend && fightSqr <= homeFightSqr;
		for (Int i = 0; i < idleCount; ++i)
			if (maverickGroundReach(idle[i]) > 0.0f && (fit[i] || homeFight))
				idle[i]->getAI()->aiAttackMoveToPosition(&fight, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		m_strategy = "Joining the fight";
		if (TheGlobalData->m_aiTrace)
			printf("GX_IDLE_JOIN %u %d %d %.0f %.0f %.0f %.0f\n", now, me, idleCount, idlePower, fightTheirs, fight.x, fight.y);
		return;
	}
	// The rally of a gathering wave is their place already.
	if (scan.assemble || scan.defendingHome)
		return;

	// The front: toward the nearest enemy start, behind our defences on that side.
	Coord3D enemy{};
	Real enemySqr = FLT_MAX;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		Coord3D start;
		if (p == m_player || !p->isPlayableSide() || !p->isPlayerActive() || !p->getDefaultTeam() ||
		    m_player->getRelationship(p->getDefaultTeam()) != ENEMIES || !maverickStartPositionLoc(p->getMpStartIndex(), &start))
			continue;
		const Real d = wingDist(start, m_baseCenter);
		if (d < enemySqr) { enemySqr = d; enemy = start; }
	}
	if (enemySqr == FLT_MAX)
		return;
	const Real len = WWMath::Sqrtf(enemySqr);
	if (len < 400.0f)
		return;
	const Real dx = (enemy.x - m_baseCenter.x) / len, dy = (enemy.y - m_baseCenter.y) / len;
	Real line = 0.0f;
	Int defences = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || !o->isKindOf(KINDOF_FS_BASE_DEFENSE))
			continue;
		const Real along = (o->getPosition()->x - m_baseCenter.x) * dx + (o->getPosition()->y - m_baseCenter.y) * dy;
		if (along > 0.0f && along < m_baseRadius * 2.0f) { line += along; ++defences; }
	}
	const Real reach = defences ? max(120.0f, line / defences - 120.0f) : m_baseRadius * 0.7f;
	Coord3D post;
	post.x = m_baseCenter.x + dx * min(reach, len * 0.3f);
	post.y = m_baseCenter.y + dy * min(reach, len * 0.3f);
	post.z = TheTerrainLogic->getGroundHeight(post.x, post.y);
	Int moved = 0;
	for (Int i = 0; i < idleCount; ++i)
	{
		Object *o = idle[i];
		if (!fit[i] || wingDist(*o->getPosition(), post) < sqr(180.0f))
			continue;
		// Spread them a little, side by side across the front.
		const Real side = Real((i % 7) - 3) * 45.0f;
		Coord3D spot = post;
		spot.x += -dy * side;
		spot.y += dx * side;
		spot.z = TheTerrainLogic->getGroundHeight(spot.x, spot.y);
		if (!TheAI->pathfinder()->clientSafeQuickDoesPathExist(o->getAI()->getLocomotorSet(), o->getPosition(), &spot))
			continue;
		if (allDefend)
			o->getAI()->aiAttackMoveToPosition(&spot, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		else
			o->getAI()->aiMoveToPosition(&spot, CMD_FROM_AI);
		++moved;
	}
	if (moved && TheGlobalData->m_aiTrace)
		printf("GX_IDLE_POST %u %d %d %.0f %.0f\n", now, me, moved, post.x, post.y);
}
