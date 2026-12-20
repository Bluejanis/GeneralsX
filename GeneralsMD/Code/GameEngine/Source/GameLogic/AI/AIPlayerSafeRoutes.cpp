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

// AIPlayerSafeRoutes.cpp ///////////////////////////////////////////////////////////////////////
// GeneralsX @feature ClaudeCode 19/12/2026 Janis: routes scored by the known guns along the way.
// A unit going home goes round the guns between it and home, and one pulling out of a fight leaves
// by the quietest way, not straight through the enemy. The ideas are GeneralsReforged's
// aiDetourWaypoint and aiRetreatFallbackPoint (GPL), here on our own threat map (rebuildInfluence).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"
#include "GameLogic/Module/StealthUpdate.h"

using namespace MaverickAI;

namespace
{
// One sample per cell of the threat map.
const Real ROUTE_STEP = 100.0f;
// Known stealth detectors weigh more than any gun for a unit that lives by staying unseen.
const Real DETECTOR_WEIGHT = 1000.0f;
const Real DETECTOR_REACH = 450.0f;
const Int MAX_EYES = 48;

struct Eyes
{
	Coord3D at[MAX_EYES];
	Int count = 0;
};

void gatherEyes(const Player *player, Eyes *eyes)
{
	const Int me = player->getPlayerIndex();
	// Dozers and workers carry a detector that finds only mines; before the stealth hunt they counted as eyes.
	const Bool mineOnlyKnown = TheGameLogic->followsAIRules(AI_RULES_STEALTH_HUNT);
	for (Object *o = TheGameLogic->getFirstObject(); o && eyes->count < MAX_EYES; o = o->getNextObject())
		if (!o->isEffectivelyDead() && player->getRelationship(o->getTeam()) == ENEMIES && maverickKnowsAbout(o, me) &&
		    maverickTemplateHasModule(o->getTemplate(), "StealthDetectorUpdate") && !(mineOnlyKnown && o->isKindOf(KINDOF_DOZER)))
			eyes->at[eyes->count++] = *o->getPosition();
}

// Without a map only the detectors count: guns cannot shoot what they cannot see.
Real threatAt(const AIInfluenceMap *map, const Eyes *eyes, Real x, Real y)
{
	Real sum = map ? map->enemyAt(x, y) : 0.0f;
	for (Int i = 0; eyes && i < eyes->count; ++i)
		if (sqr(x - eyes->at[i].x) + sqr(y - eyes->at[i].y) < sqr(DETECTOR_REACH))
			sum += DETECTOR_WEIGHT;
	return sum;
}

// The threat summed at every step of the straight walk, the end included and the start, where the
// walker already stands, not.
Real sumAlong(const AIInfluenceMap *map, const Eyes *eyes, const Coord3D &from, const Coord3D &to)
{
	const Real dx = to.x - from.x;
	const Real dy = to.y - from.y;
	const Int samples = Int(sqrtf(dx * dx + dy * dy) / ROUTE_STEP + 0.5f);
	Real sum = 0.0f;
	for (Int i = 1; i <= samples; ++i)
		sum += threatAt(map, eyes, from.x + dx * i / samples, from.y + dy * i / samples);
	return sum;
}

Bool onMap(const Coord3D &p)
{
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	return p.x > extent.lo.x + 50.0f && p.y > extent.lo.y + 50.0f && p.x < extent.hi.x - 50.0f && p.y < extent.hi.y - 50.0f;
}

Bool canWalk(const Object *unit, const Coord3D &from, const Coord3D &to)
{
	const AIUpdateInterface *ai = unit->getAI();
	return ai && TheAI->pathfinder()->clientSafeQuickDoesPathExist(ai->getLocomotorSet(), &from, &to);
}

Bool detourVia(const AIInfluenceMap *map, const Eyes *seen, const Object *unit, const Coord3D &to, Coord3D *way)
{
	const Coord3D &from = *unit->getPosition();
	const Real straight = sumAlong(map, seen, from, to);
	const Real dx = to.x - from.x;
	const Real dy = to.y - from.y;
	const Real length = sqrtf(dx * dx + dy * dy);
	const Int samples = Int(length / ROUTE_STEP + 0.5f);
	if (straight <= 0.0f || samples < 2)
		return FALSE;

	Int hottest = 1;
	Real hottestThreat = -1.0f;
	for (Int i = 1; i <= samples; ++i)
	{
		const Real threat = threatAt(map, seen, from.x + dx * i / samples, from.y + dy * i / samples);
		if (threat > hottestThreat)
		{
			hottest = i;
			hottestThreat = threat;
		}
	}
	const Real hotX = from.x + dx * hottest / samples;
	const Real hotY = from.y + dy * hottest / samples;
	static const Real kReach[] = { 3.0f, 6.0f, 9.0f, 12.0f };
	Bool found = FALSE;
	Real best = 0.0f;
	for (Real reach : kReach)
	{
		for (Int side = 1; side >= -1; side -= 2)
		{
			Coord3D at = {hotX - dy / length * side * reach * ROUTE_STEP, hotY + dx / length * side * reach * ROUTE_STEP, 0.0f};
			if (!onMap(at))
				continue;
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			const Real threat = sumAlong(map, seen, from, at) + sumAlong(map, seen, at, to);
			if ((found && threat >= best) || threat >= 0.5f * straight || !canWalk(unit, from, at) || !canWalk(unit, at, to))
				continue;
			found = TRUE;
			best = threat;
			*way = at;
		}
	}
	return found;
}
}

Real AIPlayer::threatAlong(const Coord3D &from, const Coord3D &to, Bool detectors) const
{
	Eyes eyes;
	if (detectors)
		gatherEyes(m_player, &eyes);
	return sumAlong(&m_influence, detectors ? &eyes : nullptr, from, to);
}

// A waypoint off the straight walk to 'to' that goes round the worst of it: spots square to the line's
// hottest point, 3 to 12 steps to either side. The one whose two legs sum the least is taken when that
// is under half the straight walk. The pathfinder knows nothing of the threat, so this is all the going round.
Bool AIPlayer::detourWaypoint(const Object *unit, const Coord3D &to, Bool detectors, Coord3D *way) const
{
	Eyes eyes;
	if (detectors)
		gatherEyes(m_player, &eyes);
	return detourVia(&m_influence, detectors ? &eyes : nullptr, unit, to, way);
}

// Where a unit pulling out stops: the first spot on its way home, or 45 or 90 degrees off it, with no
// known gun on it or one step further. Of those ways the one with the least threat along it, and of two
// about as quiet the one out sooner. FALSE when no way is out before it would have walked home.
Bool AIPlayer::fallbackPoint(const Object *unit, const Coord3D &home, Coord3D *out) const
{
	const Coord3D &from = *unit->getPosition();
	const Real dx = home.x - from.x;
	const Real dy = home.y - from.y;
	const Real homeDist = sqrtf(dx * dx + dy * dy);
	if (homeDist < 2.0f * ROUTE_STEP)
		return FALSE;
	const Real hx = dx / homeDist;
	const Real hy = dy / homeDist;
	const Real r = 0.70710678f;
	const Real ways[5][2] = { { hx, hy }, { r * (hx - hy), r * (hx + hy) }, { r * (hx + hy), r * (hy - hx) }, { -hy, hx }, { hy, -hx } };
	Int best = -1;
	Real bestWalk = 0.0f;
	Real bestThreat = 0.0f;
	for (Int w = 0; w < 5; ++w)
	{
		Real walk = -1.0f;
		for (Real along = ROUTE_STEP; along + ROUTE_STEP < homeDist; along += ROUTE_STEP)
		{
			const Coord3D next = {from.x + ways[w][0] * (along + ROUTE_STEP), from.y + ways[w][1] * (along + ROUTE_STEP), 0.0f};
			if (!onMap(next))
				break;
			if (m_influence.enemyAt(from.x + ways[w][0] * along, from.y + ways[w][1] * along) <= 0.0f && m_influence.enemyAt(next.x, next.y) <= 0.0f)
			{
				walk = along + ROUTE_STEP;
				break;
			}
		}
		if (walk < 0.0f)
			continue;
		Coord3D end = {from.x + ways[w][0] * walk, from.y + ways[w][1] * walk, 0.0f};
		end.z = TheTerrainLogic->getGroundHeight(end.x, end.y);
		if (!canWalk(unit, from, end))
			continue;
		const Real threat = sumAlong(&m_influence, nullptr, from, end);
		const Bool quieter = threat < 0.9f * bestThreat;
		const Bool asQuietAndSooner = 0.9f * threat <= bestThreat && walk + ROUTE_STEP < bestWalk;
		if (best < 0 || quieter || asQuietAndSooner)
		{
			best = w;
			bestWalk = walk;
			bestThreat = threat;
			*out = end;
		}
	}
	return best >= 0;
}

// A move that goes round the known guns when there is a much quieter way; the plain move otherwise.
void AIPlayer::routeMove(Object *unit, const Coord3D &to)
{
	Coord3D way;
	if (TheGameLogic->followsAIRules(AI_RULES_SAFE_ROUTES) && detourWaypoint(unit, to, FALSE, &way))
	{
		unit->getAI()->aiMoveToPosition(&way, CMD_FROM_AI);
		if (TheGlobalData->m_aiTrace)
			printf("GX_DETOUR %u %d %d %s %.0f %.0f\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), int(unit->getID()),
			       unit->getTemplate()->getName().str(), way.x, way.y);
		return;
	}
	unit->getAI()->aiMoveToPosition(&to, CMD_FROM_AI);
	// Traced from the rules before this one on, to compare retreats with and without detours; older rules
	// keep their traces as they were, so old and new builds can be compared line by line.
	if (TheGlobalData->m_aiTrace && TheGameLogic->followsAIRules(AI_RULES_HIJACK_DOZERS))
		printf("GX_HOMEWARD %u %d %d %s\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), int(unit->getID()), unit->getTemplate()->getName().str());
}

// GeneralsX @feature ClaudeCode 20/12/2026 Janis: Jarmen Kell and the Stealth General's Hijacker stay hidden on the
// move, so only a stealth detector can give them away. Kell walks up to his prize round the detectors.

// A unit that stays stealthed while it walks.
Bool AIPlayer::movesUnseen(const Object *unit)
{
	const StealthUpdate *stealth = unit->getStealth();
	return stealth && !(stealth->getStealthLevel() & STEALTH_NOT_WHILE_MOVING);
}

Bool AIPlayer::detectorNear(const Coord3D &at, Real radius) const
{
	Eyes eyes;
	gatherEyes(m_player, &eyes);
	for (Int i = 0; i < eyes.count; ++i)
		if (wingDist(eyes.at[i], at) < sqr(radius))
			return TRUE;
	return FALSE;
}

// Sends the unit to a waypoint round the known detectors and guns between it and 'to' when one is much
// quieter; FALSE when the straight way is as good, and the caller gives its own order.
Bool AIPlayer::sneakTo(Object *unit, const Coord3D &to)
{
	Eyes eyes;
	gatherEyes(m_player, &eyes);
	Coord3D way;
	if (!detourVia(nullptr, &eyes, unit, to, &way))
		return FALSE;
	unit->getAI()->aiMoveToPosition(&way, CMD_FROM_AI);
	if (TheGlobalData->m_aiTrace)
		printf("GX_SNEAK %u %d %d %s %.0f %.0f\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), int(unit->getID()),
		       unit->getTemplate()->getName().str(), way.x, way.y);
	return TRUE;
}

// GeneralsX @bugfix ClaudeCode 20/12/2026 Janis: a move to a building's centre, or past a cliff, has no way there,
// and the pathfinder ends the path at the closest ground in a straight line, which can be across a ridge from it.
// The units stood there for the rest of the match. They get the nearest spot they can reach instead.
void AIPlayer::fixUnreachableGoals()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_FIELD_FIXES))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if ((now + 23 * m_player->getPlayerIndex()) % (3 * LOGICFRAMES_PER_SECOND) != 0)
		return;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		AIUpdateInterface *ai = o->getAI();
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || o->isContained() || !ai ||
		    o->isKindOf(KINDOF_STRUCTURE) || o->isKindOf(KINDOF_AIRCRAFT) || ai->getCurrentVictim())
			continue;
		const StateID state = ai->getCurrentStateID();
		if (state != AI_MOVE_TO && state != AI_ATTACK_MOVE_TO)
			continue;
		const Coord3D *goal = ai->getGoalPosition();
		Path *path = ai->getPath();
		if (!goal || !path || !path->getLastNode() || ai->isPathAvailable(goal))
			continue;
		const Coord3D &end = *path->getLastNode()->getPosition();
		if (sqr(end.x - goal->x) + sqr(end.y - goal->y) < sqr(300.0f))
			continue;
		Coord3D reach = *goal;
		if (!TheAI->pathfinder()->adjustToPossibleDestination(o, ai->getLocomotorSet(), &reach) || !ai->isPathAvailable(&reach) ||
		    sqr(reach.x - goal->x) + sqr(reach.y - goal->y) >= sqr(end.x - goal->x) + sqr(end.y - goal->y))
			continue;
		if (TheGlobalData->m_aiTrace)
			printf("GX_REACH %u %d %d %s %.0f %.0f -> %.0f %.0f\n", now, m_player->getPlayerIndex(), int(o->getID()),
			       o->getTemplate()->getName().str(), goal->x, goal->y, reach.x, reach.y);
		if (state == AI_ATTACK_MOVE_TO)
			ai->aiAttackMoveToPosition(&reach, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		else
			ai->aiMoveToPosition(&reach, CMD_FROM_AI);
	}
}
