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

// AIPlayerHitAndRun.cpp ///////////////////////////////////////////////////////////////////////
// GLA hit and run: Rocket Buggies fire a volley and pull back while they reload, Scud Launchers
// shoot from a tunnel close to an enemy base and hide in it again.
///////////////////////////////////////////////////////////////////////////////////////////////////

// GeneralsX @feature ClaudeCode 19/12/2026 Janis's tactics as a GLA player. Buggies are fast enough to strike
// and leave before anything that cannot outrange them hits back. A Scud pops out of a well placed tunnel,
// fires and goes back in. Neither keeps state, so saved games keep their format.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"

using namespace MaverickAI;

namespace
{
Bool nameHas(const Object *o, const char *part)
{
	return strstr(o->getTemplate()->getName().str(), part) != nullptr;
}

Bool seenEnemy(const Player *player, const Object *o)
{
	return !o->isEffectivelyDead() && player->getRelationship(o->getTeam()) == ENEMIES &&
	       maverickKnowsAbout(o, player->getPlayerIndex()) &&
	       (!o->testStatus(OBJECT_STATUS_STEALTHED) || o->testStatus(OBJECT_STATUS_DETECTED));
}

// The known enemy on the ground that reaches deepest past this point with its weapon.
const Object *nearestDanger(const Player *player, const Coord3D &pos, Real *reachOut, Real *distOut)
{
	const Object *worst = nullptr;
	Real worstInside = -1.0e9f;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isContained() || !o->isKindOf(KINDOF_CAN_ATTACK) || o->isKindOf(KINDOF_AIRCRAFT) || o->isDisabled() ||
		    o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || !seenEnemy(player, o))
			continue;
		const Real dSqr = wingDist(*o->getPosition(), pos);
		if (dSqr > sqr(650.0f))
			continue;
		const Real reach = maverickGroundReach(o);
		const Real dist = sqrtf(dSqr);
		if (reach > 0.0f && reach - dist > worstInside)
		{
			worstInside = reach - dist;
			worst = o;
			*reachOut = reach;
			*distOut = dist;
		}
	}
	return worst;
}

// Inside the reach of a known enemy defense, with some room to spare.
Bool coveredByDefense(const Player *player, const Coord3D &pos, Real margin)
{
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (!o->isKindOf(KINDOF_STRUCTURE) || !o->isKindOf(KINDOF_CAN_ATTACK) || !seenEnemy(player, o))
			continue;
		const Real reach = maverickGroundReach(o);
		if (reach > 0.0f && wingDist(*o->getPosition(), pos) < sqr(reach + margin))
			return TRUE;
	}
	return FALSE;
}

// The best known enemy building at Scud distance from a point: power and defenses first.
Object *scudTarget(const Player *player, const Coord3D &from, Real nearest, Real farthest)
{
	Object *best = nullptr;
	Real bestWorth = 0.0f;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (!o->isKindOf(KINDOF_STRUCTURE) || !seenEnemy(player, o) || o->isKindOf(KINDOF_IMMUNE_TO_CAPTURE))
			continue;
		const Real dSqr = wingDist(*o->getPosition(), from);
		if (dSqr < sqr(nearest) || dSqr > sqr(farthest))
			continue;
		const Player *owner = o->getControllingPlayer();
		Real worth = owner ? INT_TO_REAL(o->getTemplate()->calcCostToBuild(owner)) : 0.0f;
		if (o->isKindOf(KINDOF_FS_POWER))
			worth *= 2.0f;
		else if (o->isKindOf(KINDOF_FS_BASE_DEFENSE))
			worth *= 1.5f;
		if (worth > bestWorth)
		{
			best = o;
			bestWorth = worth;
		}
	}
	return best;
}

const Real kScudNearest = 215.0f;	// the Scud's minimum range is 200
const Real kScudFarthest = 335.0f;	// and its range 350
}

void AIPlayer::doHitAndRun()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_HIT_AND_RUN) || !m_baseCenterSet)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	// Twice a second: a volley takes about one second, the reload six.
	if ((now + 5 * m_player->getPlayerIndex()) % (LOGICFRAMES_PER_SECOND / 2) != 0)
		return;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || o->isContained() || o->isDisabled() ||
		    !o->getAI() || !nameHas(o, "RocketBuggy"))
			continue;
		const Weapon *weapon = o->getCurrentWeapon();
		if (!weapon)
			continue;
		const Coord3D &pos = *o->getPosition();
		Real reach = 0.0f, dist = 0.0f;
		const Object *danger = nearestDanger(m_player, pos, &reach, &dist);
		if (!danger)
			continue;
		AIUpdateInterface *ai = o->getAI();
		const WeaponStatus status = weapon->getStatus();
		// Mid-volley: empty the clip first.
		if (status == BETWEEN_FIRING_SHOTS || status == PRE_ATTACK)
			continue;
		const Real range = weapon->getAttackRange(o);
		const BodyModuleInterface *body = o->getBodyModule();
		const Bool hurt = body && body->getHealth() < 0.4f * body->getMaxHealth();
		if ((status == RELOADING_CLIP || status == OUT_OF_AMMO || hurt) && dist < reach + 60.0f)
		{
			if (ai->isMoving() && !ai->getCurrentVictim())
				continue;
			// Out of its reach, partly toward home so the way back stays known ground.
			Coord3D away = {pos.x - danger->getPosition()->x, pos.y - danger->getPosition()->y, 0.0f};
			Coord3D home = {m_baseCenter.x - pos.x, m_baseCenter.y - pos.y, 0.0f};
			away.normalize();
			home.normalize();
			const Real step = clamp(100.0f, reach + 90.0f - dist, 240.0f);
			Coord3D back = {pos.x + step * (0.75f * away.x + 0.25f * home.x), pos.y + step * (0.75f * away.y + 0.25f * home.y), 0.0f};
			back.z = TheTerrainLogic->getGroundHeight(back.x, back.y);
			if (!TheAI->pathfinder()->clientSafeQuickDoesPathExist(ai->getLocomotorSet(), &pos, &back))
			{
				back = maverickComputeOffsetToward(pos, m_baseCenter, step);
				back.z = TheTerrainLogic->getGroundHeight(back.x, back.y);
			}
			// GeneralsX @feature ClaudeCode 19/12/2026 Janis: of the step straight back and 45 degrees to either
			// side, the one onto the quietest ground: away from one gun is often under the next.
			if (TheGameLogic->followsAIRules(AI_RULES_SAFE_ROUTES))
			{
				const Coord3D straight = back;
				Real quietest = m_influence.enemyAt(back.x, back.y);
				for (Int side = 1; side >= -1 && quietest > 0.0f; side -= 2)
				{
					const Real bx = straight.x - pos.x, by = straight.y - pos.y;
					Coord3D turned = {pos.x + 0.70710678f * (bx - side * by), pos.y + 0.70710678f * (by + side * bx), 0.0f};
					turned.z = TheTerrainLogic->getGroundHeight(turned.x, turned.y);
					const Real threat = m_influence.enemyAt(turned.x, turned.y);
					if (threat < 0.9f * quietest && TheAI->pathfinder()->clientSafeQuickDoesPathExist(ai->getLocomotorSet(), &pos, &turned))
					{
						back = turned;
						quietest = threat;
					}
				}
			}
			ai->aiMoveToPosition(&back, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_HITRUN %u %d %d back %d %s %.0f %.0f\n", now, m_player->getPlayerIndex(), int(o->getID()),
				       int(danger->getID()), danger->getTemplate()->getName().str(), dist, reach);
			continue;
		}
		// Loaded and longer-ranged than the threat: strike it from beyond its reach, if nothing else covers that spot.
		if (status == READY_TO_FIRE && !hurt && reach < range - 20.0f && dist < range + 160.0f &&
		    ai->getCurrentVictim() != danger &&
		    o->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, danger, CMD_FROM_AI) >= ATTACKRESULT_POSSIBLE_AFTER_MOVING)
		{
			const Coord3D firing = dist > range - 10.0f ? maverickComputeOffsetToward(*danger->getPosition(), pos, range - 10.0f) : pos;
			Real otherReach = 0.0f, otherDist = 0.0f;
			const Object *other = nearestDanger(m_player, firing, &otherReach, &otherDist);
			if (other && other != danger && otherDist < otherReach + 30.0f)
				continue;
			ai->aiAttackObject(const_cast<Object *>(danger), NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_HITRUN %u %d %d strike %d %s %.0f %.0f\n", now, m_player->getPlayerIndex(), int(o->getID()),
				       int(danger->getID()), danger->getTemplate()->getName().str(), dist, reach);
		}
	}
}

void AIPlayer::doScudTunnels()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_HIT_AND_RUN) || !m_baseCenterSet || !m_player->getSide().startsWith("GLA"))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	const UnsignedInt phase = 11 * m_player->getPlayerIndex();
	if ((now + phase) % second != 0)
		return;
	const Int me = m_player->getPlayerIndex();

	Object *scuds[24];
	Int numScuds = 0;
	Object *sites[8];
	Object *siteTargets[8];
	Int numSites = 0;
	Object *homeTunnel = nullptr;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead())
			continue;
		if (nameHas(o, "ScudLauncher") && o->getAI() && numScuds < 24)
			scuds[numScuds++] = o;
		if (!o->isKindOf(KINDOF_STRUCTURE) || !o->getContain() || !o->getContain()->isTunnelContain() || isSneakAttackTunnel(o))
			continue;
		if (!wingFinished(o))
			continue;
		const Coord3D &pos = *o->getPosition();
		if (isInOwnBase(&pos))
		{
			if (!homeTunnel || wingDist(pos, m_baseCenter) < wingDist(*homeTunnel->getPosition(), m_baseCenter))
				homeTunnel = o;
			continue;
		}
		Object *target = scudTarget(m_player, pos, kScudNearest, kScudFarthest);
		if (target && numSites < 8 && !coveredByDefense(m_player, pos, 30.0f) && armedValueNear(pos, 350.0f, FALSE) < 900)
		{
			sites[numSites] = o;
			siteTargets[numSites++] = target;
		}
	}

	// Two or three launchers once the promotion and the Palace allow them.
	if ((now + phase) % (10 * second) == 0 && m_player->getMoney()->countMoney() >= 2500)
	{
		const Int goal = m_player->getMoney()->countMoney() >= 6000 ? 3 : 2;
		Int queued = 0;
		const ThingTemplate *scud = buildableUnit("ScudLauncher", &queued);
		if (scud && numScuds + queued < goal && queueMaverickDefaultTeamUnit(scud, FALSE) && TheGlobalData->m_aiTrace)
			printf("GX_SCUD_TRAIN %u %d %d\n", now, me, numScuds + queued);
	}

	// No firing tunnel yet: dig one where a building sits at Scud distance and no known defense reaches.
	// Janis: best across a terrain wall, which the enemy's ground units have to drive around.
	if (m_scudWorker != INVALID_ID)
		walkScudWorker();
	else if (!numSites && numScuds >= 2 && (now + phase) % (45 * second) == 0 &&
	    m_player->getMoney()->countMoney() >= 1200)
		digScudTunnel();
	if (!numSites)
		return;

	TunnelTracker *network = m_player->getTunnelSystem();
	for (Int s = 0; s < numScuds; ++s)
	{
		Object *scud = scuds[s];
		AIUpdateInterface *ai = scud->getAI();
		const Weapon *weapon = scud->getCurrentWeapon();
		if (!weapon || scud->isDisabled())
			continue;
		const WeaponStatus status = weapon->getStatus();
		const Coord3D &pos = *scud->getPosition();
		if (scud->isContained())
		{
			// Loaded in the network: come out at the quietest firing tunnel.
			if (!network || status != READY_TO_FIRE || !scud->getContainedBy() || !scud->getContainedBy()->getContain() ||
			    !scud->getContainedBy()->getContain()->isTunnelContain())
				continue;
			Int quiet = 0;
			Int calm = INT_MAX;
			for (Int i = 0; i < numSites; ++i)
			{
				const Int threat = armedValueNear(*sites[i]->getPosition(), 300.0f, FALSE);
				if (threat < calm)
				{
					calm = threat;
					quiet = i;
				}
			}
			if (calm >= 600)
				continue;
			ai->aiExit(sites[quiet], CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_SCUD_OUT %u %d %d %d %s\n", now, me, int(scud->getID()), int(siteTargets[quiet]->getID()),
				       siteTargets[quiet]->getTemplate()->getName().str());
			continue;
		}
		Int site = -1;
		for (Int i = 0; i < numSites && site < 0; ++i)
			if (wingDist(pos, *sites[i]->getPosition()) < sqr(250.0f))
				site = i;
		const Object *entering = ai->getEnterTarget();
		if (site >= 0)
		{
			if (status == RELOADING_CLIP || status == OUT_OF_AMMO)
			{
				// Fired: straight back in while it reloads.
				if (entering != sites[site])
					ai->aiEnter(sites[site], CMD_FROM_AI);
			}
			else if (status == READY_TO_FIRE && !ai->getCurrentVictim() && !entering)
			{
				Object *target = scudTarget(m_player, pos, kScudNearest - 10.0f, kScudFarthest + 10.0f);
				ai->aiAttackObject(target ? target : siteTargets[site], 1, CMD_FROM_AI);
			}
			continue;
		}
		// Idle at home: into the network, ready for the next shot; without a tunnel at home, drive to the site.
		if (ai->isIdle() && !entering && isInOwnBase(&pos))
			ai->aiEnter(homeTunnel ? homeTunnel : sites[0], CMD_FROM_AI);
	}
}

namespace
{
// How far a ground unit drives between two points; a terrain wall makes it much longer than the line.
// -1: no path at all, -2: the path stops short. Start on open ground: the pathfinder moves a blocked
// goal to a free cell nearby, but a blocked start finds nothing.
Real groundDistance(const Coord3D &from, const Coord3D &to)
{
	Path *path = TheAI->pathfinder()->findGroundPath(&from, &to, 2, FALSE);
	if (!path)
		return -1.0f;
	Real length = 0.0f;
	Coord3D last = from;
	for (PathNode *node = path->getFirstNode(); node; node = node->getNext())
	{
		length += sqrtf(wingDist(last, *node->getPosition()));
		last = *node->getPosition();
	}
	deleteInstance(path);
	// A path that stops short means no way round at all.
	return wingDist(last, to) < sqr(100.0f) ? length : -2.0f;
}
}

void AIPlayer::digScudTunnel()
{
	const Int me = m_player->getPlayerIndex();
	Object *worker = findDozer(&m_baseCenter);
	const ThingTemplate *tunnel = worker ? tunnelTemplateOf(worker) : nullptr;
	if (!tunnel)
	{
		if (TheGlobalData->m_aiTrace)
			printf("GX_SCUD_NOSPOT %u %d no-worker\n", TheGameLogic->getFrame(), me);
		return;
	}
	// The nearest known enemy buildings, then twelve spots at Scud distance around each.
	struct Near { Object *obj; Real dist; };
	std::vector<Near> buildings;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->isKindOf(KINDOF_STRUCTURE) && seenEnemy(m_player, o) && !o->isKindOf(KINDOF_IMMUNE_TO_CAPTURE))
			buildings.push_back({o, wingDist(*o->getPosition(), m_baseCenter)});
	std::sort(buildings.begin(), buildings.end(), [](const Near &a, const Near &b) { return a.dist < b.dist; });
	std::vector<Coord3D> ownTunnels;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->getControllingPlayer() == m_player && !o->isEffectivelyDead() && o->getContain() && o->getContain()->isTunnelContain())
			ownTunnels.push_back(*o->getPosition());
	struct Spot { Object *target; Coord3D at; Real dist; };
	std::vector<Spot> spots;
	Int rejected[6] = {0, 0, 0, 0, 0, 0};
	Int pathNone = 0, pathShort = 0;
	for (size_t b = 0; b < buildings.size() && b < 8; ++b)
	{
		const Coord3D &center = *buildings[b].obj->getPosition();
		for (Int a = 0; a < 12; ++a)
		{
			Coord3D at = {center.x + 300.0f * Cos(a * PI / 6), center.y + 300.0f * Sin(a * PI / 6), 0.0f};
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			Bool crowded = FALSE;
			for (const Coord3D &t : ownTunnels)
				crowded = crowded || wingDist(t, at) < sqr(500.0f);
			// Ground we have seen, out of reach of defenses, where our team's army holds the field.
			const Int why = crowded ? 0 :
			    ThePartitionManager->getShroudStatusForPlayer(me, &at) == CELLSHROUD_SHROUDED ? 1 :
			    coveredByDefense(m_player, at, 80.0f) ? 2 :
			    !teamHoldsGround(at) ? 3 :
			    !TheAI->pathfinder()->clientSafeQuickDoesPathExist(worker->getAI()->getLocomotorSet(), worker->getPosition(), &at) ? 5 : -1;
			if (why >= 0)
			{
				++rejected[why];
				continue;
			}
			spots.push_back({buildings[b].obj, at, wingDist(at, m_baseCenter)});
		}
	}
	std::sort(spots.begin(), spots.end(), [](const Spot &a, const Spot &b) { return a.dist < b.dist; });
	const Spot *best = nullptr;
	Real bestScore = -1.0e12f, bestDetour = 0.0f;
	for (size_t i = 0; i < spots.size() && i < 10; ++i)
	{
		// The drive from the tunnel to the target against the 300 of the line: 1 in the open, more behind a wall.
		const Object *target = spots[i].target;
		const Coord3D edge = maverickComputeOffsetToward(*target->getPosition(), spots[i].at,
		    target->getGeometryInfo().getBoundingCircleRadius() + 30.0f);
		const Real path = groundDistance(spots[i].at, edge);
		if (path < 0.0f)
		{
			++(path < -1.5f ? pathShort : pathNone);
			continue;
		}
		const Real ground = path + target->getGeometryInfo().getBoundingCircleRadius() + 30.0f;
		const Real detour = min(6.0f, ground / 300.0f);
		const Real score = 1000.0f * detour - 0.15f * sqrtf(spots[i].dist);
		if (score > bestScore)
		{
			best = &spots[i];
			bestScore = score;
			bestDetour = detour;
		}
	}
	if (!best)
	{
		if (TheGlobalData->m_aiTrace)
			printf("GX_SCUD_NOSPOT %u %d %d %d crowded %d unseen %d defense %d unheld %d nopath %d groundpath none %d short %d\n",
			       TheGameLogic->getFrame(), me, int(buildings.size()), int(spots.size()), rejected[0], rejected[1], rejected[2], rejected[3],
			       rejected[5], pathNone, pathShort);
		return;
	}
	// Walk there first: a construction site placed from home stands alone for minutes and the enemy kills it.
	m_scudWorker = worker->getID();
	m_scudSpot = best->at;
	m_scudWalkUntil = TheGameLogic->getFrame() + 150 * LOGICFRAMES_PER_SECOND;
	worker->getAI()->aiMoveToPosition(&m_scudSpot, CMD_FROM_AI);
	if (TheGlobalData->m_aiTrace)
		printf("GX_SCUD_WALK %u %d %d %s %.0f %.0f %.1f worker %d\n", TheGameLogic->getFrame(), me, int(best->target->getID()),
		       best->target->getTemplate()->getName().str(), best->at.x, best->at.y, bestDetour, int(worker->getID()));
}

// Janis: the Scud tunnel works where our team's army holds the ground right now, and then gives
// that attack a big edge. Held: our and our allies' army there is at least twice the enemy's.
Bool AIPlayer::teamHoldsGround(const Coord3D &pos) const
{
	const Int ours = armedValueNear(pos, 500.0f, TRUE) + alliedArmyNear(m_player, pos, 500.0f);
	return ours >= 2500 && 2 * armedValueNear(pos, 450.0f, FALSE) <= ours;
}

void AIPlayer::walkScudWorker()
{
	const Int me = m_player->getPlayerIndex();
	const UnsignedInt now = TheGameLogic->getFrame();
	Object *worker = TheGameLogic->findObjectByID(m_scudWorker);
	const char *outcome = nullptr;
	if (!worker || worker->isEffectivelyDead() || worker->getControllingPlayer() != m_player)
		outcome = "worker-lost";
	else if (now > m_scudWalkUntil)
		outcome = "too-slow";
	else if (wingDist(*worker->getPosition(), m_scudSpot) < sqr(90.0f))
	{
		// Arrived: dig only if the spot is still quiet.
		const ThingTemplate *tunnel = tunnelTemplateOf(worker);
		if (!teamHoldsGround(m_scudSpot))
			outcome = "not-held";
		else if (!tunnel || !digTunnelNear(worker, tunnel, m_scudSpot, 0.0f, 90.0f))
			outcome = "no-room";
		else
		{
			outcome = "dig";
			m_strategy = "Scud tunnel";
		}
	}
	else
	{
		if (worker->getAI()->isIdle())
			worker->getAI()->aiMoveToPosition(&m_scudSpot, CMD_FROM_AI);
		return;
	}
	if (TheGlobalData->m_aiTrace)
		printf("GX_SCUD_DIG %u %d %s %.0f %.0f\n", now, me, outcome, m_scudSpot.x, m_scudSpot.y);
	m_scudWorker = INVALID_ID;
}
