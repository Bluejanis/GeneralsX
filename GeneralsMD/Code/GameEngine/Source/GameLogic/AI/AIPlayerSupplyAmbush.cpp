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

// AIPlayerSupplyAmbush.cpp ///////////////////////////////////////////////////////////////////////
// GeneralsX @feature ClaudeCode 23/12/2026 Janis: in his Nuke rush against USA two Gattling tanks waited behind the
// enemy's supply pile and shot down eleven supply Chinooks in two and a half minutes, while the Battlemasters, which
// cannot shoot at aircraft, traded with the army. The pile lies away from the base, so its guns do not reach there.
// The tanks stay until they die: a Chinook downed is worth more than a Gattling lost.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"

using namespace MaverickAI;

Bool AIPlayer::isAmbushTank(ObjectID id) const
{
	return id != INVALID_ID && (m_ambushTank[0] == id || m_ambushTank[1] == id || m_ambushTank[2] == id);
}

Bool AIPlayer::supplyAmbushWanted()
{
	return TheGameLogic->followsAIRules(AI_RULES_SUPPLY_AMBUSH) && isRushAI() && m_player->getSide().startsWith("China") &&
	    TheGameLogic->getFrame() < 900u * LOGICFRAMES_PER_SECOND && rushHasKnownOpponent("America");
}

void AIPlayer::ambushSupplies(UnsignedInt now)
{
	if (!TheGameLogic->followsAIRules(AI_RULES_SUPPLY_AMBUSH))
		return;
	if (!supplyAmbushWanted() || !m_baseCenterSet)
	{
		for (ObjectID &id : m_ambushTank)
			id = INVALID_ID;
		return;
	}
	const Int me = m_player->getPlayerIndex();
	// Each known USA supply pile gets a Gattling; before, the two waited at the pile nearest home.
	const Bool each = TheGameLogic->followsAIRules(AI_RULES_AMBUSH_EACH_SUPPLY);

	// Where the enemy's Chinooks load: the pile nearest a known USA Supply Center, or else nearest a USA start.
	Coord3D anchors[16];
	Int anchorCount = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o && anchorCount < 16; o = o->getNextObject())
		if (!o->isEffectivelyDead() && o->isKindOf(KINDOF_FS_SUPPLY_CENTER) && o->getControllingPlayer() &&
		    o->getControllingPlayer()->getSide().startsWith("America") && m_player->getRelationship(o->getTeam()) == ENEMIES &&
		    maverickKnowsAbout(o, me))
			anchors[anchorCount++] = *o->getPosition();
	for (Int i = 0; anchorCount == 0 && i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		Coord3D start;
		if (p && p != m_player && p->isPlayerActive() && p->getDefaultTeam() && p->getSide().startsWith("America") &&
		    m_player->getRelationship(p->getDefaultTeam()) == ENEMIES && maverickStartPositionLoc(p->getMpStartIndex(), &start))
			anchors[anchorCount++] = start;
	}
	struct Post { const Object *pile; Coord3D anchor; Real home; Real dx, dy; };
	Post posts[16];
	Int postCount = 0;
	for (Int a = 0; a < anchorCount; ++a)
	{
		const Object *closest = nullptr;
		Real closestDist = sqr(900.0f);
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->isKindOf(KINDOF_SUPPLY_SOURCE) && o->isKindOf(KINDOF_STRUCTURE) && !o->isEffectivelyDead() &&
			    wingDist(*o->getPosition(), anchors[a]) < closestDist)
			{
				closest = o;
				closestDist = wingDist(*o->getPosition(), anchors[a]);
			}
		if (!closest)
			continue;
		const Real home = wingDist(anchors[a], m_baseCenter);
		Int slot = -1;
		if (!each)
			slot = postCount == 0 ? postCount++ : (home < posts[0].home ? 0 : -1);
		else
		{
			// Two Supply Centers at one pile make one post, the one nearer home.
			for (Int k = 0; k < postCount && slot < 0; ++k)
				if (posts[k].pile == closest)
					slot = home < posts[k].home ? k : 16;
			if (slot < 0)
				slot = postCount++;
		}
		if (slot >= 0 && slot < 16)
			posts[slot] = {closest, anchors[a], home, 0.0f, 0.0f};
	}
	if (!postCount)
		return;
	if (each)
	{
		// The piles nearest home first, at most three.
		for (Int k = 1; k < postCount; ++k)
			for (Int j = k; j > 0 && posts[j].home < posts[j - 1].home; --j)
			{
				const Post t = posts[j];
				posts[j] = posts[j - 1];
				posts[j - 1] = t;
			}
		postCount = min(postCount, 3);
	}

	// Behind the pile, seen from the Supply Center: the pile between the tanks and the base's guns.
	for (Int k = 0; k < postCount; ++k)
	{
		const Coord3D &at = *posts[k].pile->getPosition();
		Real dx = at.x - posts[k].anchor.x, dy = at.y - posts[k].anchor.y;
		const Real len = sqrtf(dx * dx + dy * dy);
		if (len < 1.0f)
		{
			dx = at.x - m_baseCenter.x;
			dy = at.y - m_baseCenter.y;
		}
		const Real norm = sqrtf(dx * dx + dy * dy);
		if (norm < 1.0f && !each)
			return;
		posts[k].dx = norm < 1.0f ? 0.0f : dx / norm;
		posts[k].dy = norm < 1.0f ? 0.0f : dy / norm;
	}
	const Int tanks = each ? max(2, postCount) : 2;
	m_ambushWanted = tanks;

	// The Gattlings: kept while alive, others taken when one is lost.
	for (ObjectID &id : m_ambushTank)
	{
		Object *u = TheGameLogic->findObjectByID(id);
		if (!u || u->isEffectivelyDead())
			id = INVALID_ID;
	}
	for (Int t = tanks; t < 3; ++t)
		m_ambushTank[t] = INVALID_ID;
	auto missing = [&]() {
		for (Int t = 0; t < tanks; ++t)
			if (m_ambushTank[t] == INVALID_ID)
				return t;
		return -1;
	};
	for (Object *o = TheGameLogic->getFirstObject(); o && missing() >= 0; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || o->isContained() || !o->getAI() ||
		    !strstr(o->getTemplate()->getName().str(), "TankGattling") || isAmbushTank(o->getID()))
			continue;
		m_ambushTank[missing()] = o->getID();
	}

	// One tank straight behind its pile; two at one pile a little apart.
	for (Int i = 0; i < tanks; ++i)
	{
		Object *u = TheGameLogic->findObjectByID(m_ambushTank[i]);
		if (!u)
			continue;
		const Post &post = posts[i % postCount];
		if (post.dx == 0.0f && post.dy == 0.0f)
			continue;
		const Coord3D &at = *post.pile->getPosition();
		const Real reach = post.pile->getGeometryInfo().getBoundingCircleRadius() + 70.0f;
		AIUpdateInterface *ai = u->getAI();
		const Bool shared = tanks > postCount && i % postCount < tanks - postCount;
		const Real side = !each ? (i == 0 ? 0.35f : -0.35f) : !shared ? 0.0f : (i < postCount ? 0.35f : -0.35f);
		const Real c = Cos(side), s = Sin(side);
		Coord3D spot = {at.x + (post.dx * c - post.dy * s) * reach, at.y + (post.dx * s + post.dy * c) * reach, 0.0f};
		spot.z = TheTerrainLogic->getGroundHeight(spot.x, spot.y);
		if (!TheAI->pathfinder()->clientSafeQuickDoesPathExist(ai->getLocomotorSet(), u->getPosition(), &spot))
			continue;
		// Close enough, or stopped short where the ground or the pile allows no nearer: no new order every tick.
		const Real away = wingDist(*u->getPosition(), spot);
		if (ai->getCurrentVictim() || away < sqr(90.0f) || (!ai->isMoving() && away < sqr(200.0f)) ||
		    now < m_ambushOrderedAt[i] + 3u * LOGICFRAMES_PER_SECOND)
			continue;
		const Coord3D *goal = ai->getGoalPosition();
		if (ai->isMoving() && goal && wingDist(*goal, spot) < sqr(60.0f))
			continue;
		routeMove(u, spot);
		m_ambushOrderedAt[i] = now;
		if (TheGlobalData->m_aiTrace)
			printf("GX_AMBUSH %u %d %d %s %.0f %.0f\n", now, me, int(u->getID()), post.pile->getTemplate()->getName().str(), spot.x, spot.y);
	}
}
