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
#include <algorithm>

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

void AIPlayer::doBattleBuses(Bool focused)
{
	if (!TheGameLogic->followsAIRules(AI_RULES_BATTLE_BUSES) || !m_baseCenterSet || !m_player->getSide().startsWith("GLA"))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	const Bool refined = TheGameLogic->followsAIRules(AI_RULES_REFINED_STAGING);
	const Bool recovery = TheGameLogic->followsAIRules(AI_RULES_BUSTER_RECOVERY);
	const Bool fast = TheGameLogic->followsAIRules(AI_RULES_FAST_RAID_CREWS);
	if ((!focused && now < 600 * second) || (now + 11 * m_player->getPlayerIndex()) % ((refined ? 2 : 5) * second) != 0)
		return;
	const Int me = m_player->getPlayerIndex();
	const Int money = m_player->getMoney()->countMoney();

	// GeneralsX @feature Codex 21/12/2026 Reserve seats while infantry are in transit, then deploy crewed buses with the army.
	if (TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES))
	{
		struct Bus { Object *o; Int aboard; Int reserved; Int capacity; };
		std::vector<Bus> buses;
		std::vector<Object *> rockets;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || !o->getAI()) continue;
			if (isBattleBus(o) && o->getContain())
				buses.push_back({o, Int(o->getContain()->getContainCount()), 0, o->getContain()->getContainMax()});
			else if (isRocketSoldier(o) && !o->isContained()) rockets.push_back(o);
		}
		for (Object *rocket : rockets)
			for (Bus &bus : buses)
				if (rocket->getAI()->getEnterTarget() == bus.o) ++bus.reserved;
		// Finish filling an established crew before splitting a handful of
		// infantry across several empty vehicles. Stable object order breaks ties.
		if (refined)
			std::stable_sort(buses.begin(), buses.end(), [](const Bus &a, const Bus &b) {
				return a.aboard + a.reserved > b.aboard + b.reserved;
			});
		Int need = 0;
		for (Bus &bus : buses)
		{
			const Coord3D &at = *bus.o->getPosition();
			const Bool home = wingDist(at, m_baseCenter) < sqr(max(600.0f, 1.5f * m_baseRadius));
			Real ours, theirs;
			localGroundPower(m_player, at, 500.0f, &ours, &theirs);
			if (TheGlobalData->m_aiTrace) printf("GX_BUS_OCCUPANCY %u %d %d %d %d\n", now, me, int(bus.o->getID()), bus.aboard, bus.reserved);
			const Bool quiet = theirs <= 0.0f;
			const Bool safeToBoard = fast ? ours >= theirs * 1.25f : quiet;
			Bool nearbyCrew = FALSE;
			if (fast && safeToBoard && bus.aboard < bus.capacity)
				for (Object *r : rockets)
					if (!r->getAI()->getEnterTarget() && wingDist(*r->getPosition(), at) < sqr(400.0f)) { nearbyCrew = TRUE; break; }
			if (refined && TheGlobalData->m_aiTrace)
			{
				Int available = 0, fighting = 0, distant = 0;
				for (Object *r : rockets)
					if (!r->getAI()->getEnterTarget())
					{
						if (wingDist(*r->getPosition(), at) >= sqr(800.0f)) ++distant;
						else if (r->getAI()->isAttacking()) ++fighting;
						else ++available;
					}
				printf("GX_BUS_DETAIL %u %d %d %d %d %d %d %d %d %.0f %.0f\n", now, me, int(bus.o->getID()), int(home),
				       int(bus.o->getAI()->isIdle()), int(bus.o->getAI()->isAttacking()), available, fighting, distant, ours, theirs);
			}
			// At home, a bus should wait for its full crew rather than leave as
			// soon as four rockets happen to be onboard. Deploy in an emergency.
			if (bus.aboard >= 4 && (!fast || !safeToBoard || (!bus.reserved && !nearbyCrew)) && (bus.aboard >= bus.capacity || !home || (refined ? theirs > 0.0f : !bus.reserved)))
			{
				Object *target = nullptr;
				Real best = 0;
				if (bus.o->getAI()->isIdle() && ours >= theirs * 1.2f)
					for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
					{
						const Bool mobile = fast && (o->isKindOf(KINDOF_VEHICLE) || o->isKindOf(KINDOF_INFANTRY)) && !o->isAirborneTarget() && !o->isContained();
						if ((!o->isKindOf(KINDOF_STRUCTURE) && !mobile) || o->isEffectivelyDead() || m_player->getRelationship(o->getTeam()) != ENEMIES ||
						    !maverickKnowsAbout(o, me) || TheGameLogic->isNoRushProtected(o, m_player)) continue;
						Real friendly, enemy;
						localGroundPower(m_player, *o->getPosition(), 650.0f, &friendly, &enemy);
						if (friendly < max(2500.0f, enemy * 1.2f)) continue;
						Coord3D approach = maverickComputeOffsetToward(*o->getPosition(), at, 160.0f);
						const Real d = wingDist(at, approach) * (mobile ? 0.65f : 1.0f);
						if ((!target || d < best) && TheAI->pathfinder()->clientSafeQuickDoesPathExist(bus.o->getAI()->getLocomotorSet(), &at, &approach))
						{ target = o; best = d; }
					}
				if (target)
				{
					if (fast && !target->isKindOf(KINDOF_STRUCTURE))
					{
						// Passengers fire autonomously; move the bus into their range.
						Coord3D approach = maverickComputeOffsetToward(*target->getPosition(), at, 140.0f);
						bus.o->getAI()->aiMoveToPosition(&approach, CMD_FROM_AI);
						if (TheGlobalData->m_aiTrace) printf("GX_BUS_TARGET %u %d %d %d %s %d\n", now, me, int(bus.o->getID()), int(target->getID()), target->getTemplate()->getName().str(), bus.aboard);
					}
					else bus.o->getAI()->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
					if (TheGlobalData->m_aiTrace) printf("GX_BUS_READY %u %d %d %d\n", now, me, int(bus.o->getID()), bus.aboard);
					continue;
				}
				// No exposed building within the army's reach? Join a reachable
				// allied combat group actually fighting, rather than wait alone.
				if (recovery && bus.o->getAI()->isIdle() && !bus.reserved && ours >= theirs)
				{
					Object *anchor = nullptr;
					Coord3D join = {};
					Real nearest = sqr(1800.0f);
					for (Object *ally = TheGameLogic->getFirstObject(); ally; ally = ally->getNextObject())
					{
						if (ally == bus.o || !wingFinished(ally) || ally->isContained() || ally->isKindOf(KINDOF_STRUCTURE) || ally->isKindOf(KINDOF_AIRCRAFT) ||
						    ally->isKindOf(KINDOF_DOZER) || ally->isKindOf(KINDOF_HARVESTER) || !ally->getAI() ||
						    (ally->getControllingPlayer() != m_player && m_player->getRelationship(ally->getTeam()) != ALLIES) || !ally->getAI()->getCurrentVictim()) continue;
						const Coord3D pos = maverickComputeOffsetToward(*ally->getPosition(), m_baseCenter, 120.0f);
						const Real d = wingDist(at, pos);
						if (d < sqr(220.0f) || d >= nearest) continue;
						Real friendly, enemy;
						localGroundPower(m_player, pos, 500.0f, &friendly, &enemy);
						if (friendly < max(2500.0f, enemy * 1.2f) || threatAlong(at, pos, FALSE) > 3000.0f ||
						    !TheAI->pathfinder()->clientSafeQuickDoesPathExist(bus.o->getAI()->getLocomotorSet(), &at, &pos)) continue;
						anchor = ally; join = pos; nearest = d;
					}
					if (anchor)
					{
						bus.o->getAI()->aiMoveToPosition(&join, CMD_FROM_AI);
						if (TheGlobalData->m_aiTrace) printf("GX_BUS_JOIN %u %d %d %d %d\n", now, me, int(bus.o->getID()), int(anchor->getID()), bus.aboard);
						continue;
					}
				}
			}
			if (bus.aboard >= bus.capacity || theirs > ours || (!home && !(refined && safeToBoard && (recovery || bus.aboard < 4)))) continue;
			if (!recovery && (bus.aboard < 4 || (refined && home && quiet && bus.reserved)) && !bus.o->getAI()->isIdle())
				bus.o->getAI()->aiIdle(CMD_FROM_AI);
			while (bus.aboard + bus.reserved < bus.capacity)
			{
				Object *nearest = nullptr;
				Real dist = sqr(800.0f);
				for (Object *r : rockets)
				{
					const Real d = wingDist(*r->getPosition(), at);
					if (d < dist && !r->getAI()->getEnterTarget() && (!r->getAI()->isAttacking() || (fast && safeToBoard && d < sqr(400.0f))) &&
					    bus.o->getContain()->isValidContainerFor(r, true) &&
					    TheAI->pathfinder()->clientSafeQuickDoesPathExist(r->getAI()->getLocomotorSet(), r->getPosition(), &at))
					{ nearest = r; dist = d; }
				}
				if (!nearest) break;
				nearest->getAI()->aiEnter(bus.o, CMD_FROM_AI);
				++bus.reserved;
				rockets.erase(std::find(rockets.begin(), rockets.end(), nearest));
				if (TheGlobalData->m_aiTrace) printf("GX_BUS_BOARD %u %d %d %s %d\n", now, me, int(nearest->getID()), nearest->getTemplate()->getName().str(), int(bus.o->getID()));
			}
			// Stop only if a passenger is actually boarding. Repeatedly idling
			// a moving empty bus would interrupt its own muster move every tick.
			if (recovery && safeToBoard && bus.reserved && !bus.o->getAI()->isIdle()) bus.o->getAI()->aiIdle(CMD_FROM_AI);
			if (refined && quiet && bus.aboard < bus.capacity && !bus.reserved && (!recovery || home || bus.aboard < 4))
			{
				// Recover undercrewed buses stranded outside base (e.g. reclaimed
				// after a Jarmen snipe), and assemble close to infantry production.
				Coord3D muster = m_baseCenter;
				Real best = 1.0e9f;
				for (Object *b = TheGameLogic->getFirstObject(); b; b = b->getNextObject())
					if (b->getControllingPlayer() == m_player && wingFinished(b) && b->isKindOf(KINDOF_FS_BARRACKS))
					{
						Coord3D pos = maverickComputeOffsetToward(*b->getPosition(), at, 125.0f);
						const Real d = wingDist(at, pos);
						if (d < best && TheAI->pathfinder()->clientSafeQuickDoesPathExist(bus.o->getAI()->getLocomotorSet(), &at, &pos) &&
						    threatAlong(at, pos, FALSE) <= 0.0f)
						{ best = d; muster = pos; }
					}
				if ((!home || best < 1.0e9f) && wingDist(at, muster) > sqr(300.0f) && threatAlong(at, muster, FALSE) <= 0.0f &&
				    (!bus.o->getAI()->isMoving() || wingDist(*bus.o->getAI()->getGoalPosition(), muster) > sqr(100.0f)))
				{
					bus.o->getAI()->aiMoveToPosition(&muster, CMD_FROM_AI);
					if (TheGlobalData->m_aiTrace) printf("GX_BUS_MUSTER %u %d %d %d %.0f %.0f\n", now, me, int(bus.o->getID()), bus.aboard, muster.x, muster.y);
				}
			}
			need += max(0, bus.capacity - bus.aboard - bus.reserved);
		}
		if (focused) return;
		Int queued = 0;
		const Int wanted = money >= 6000 ? 3 : 2;
		if (!TheGameLogic->followsAIRules(AI_RULES_FORWARD_STAGING))
		{
			if (Int(buses.size()) < wanted && money >= 2500)
				if (const ThingTemplate *bus = buildableUnit("BattleBus", &queued))
					if (!queued) queueMaverickDefaultTeamUnit(bus, FALSE);
			if (need > 0 && money >= 600)
				if (const ThingTemplate *rocket = buildableUnit("TunnelDefender", &queued))
					if (queued < min(2, need)) queueMaverickDefaultTeamUnit(rocket, FALSE);
			return;
		}
		// GeneralsX @feature Codex 21/12/2026 A multi-bus force needs two
		// recruitment lines. Plan passengers while the next vehicle is building.
		Int queuedBuses = 0, barracks = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == m_player && wingFinished(o) && o->isKindOf(KINDOF_FS_BARRACKS))
				++barracks;
		const ThingTemplate *busType = buildableUnit("BattleBus", &queuedBuses);
		if (busType && Int(buses.size()) + queuedBuses < wanted && money >= 2500 && !queuedBuses)
			if (queueMaverickDefaultTeamUnit(busType, FALSE)) ++queuedBuses;
		// Existing free, unassigned rockets can crew a vehicle still in production.
		Int free = 0;
		for (Object *r : rockets)
			if (!r->getAI()->getEnterTarget() && !r->getAI()->isAttacking() &&
			    wingDist(*r->getPosition(), m_baseCenter) < sqr(800.0f)) ++free;
		need += max(0, 8 * queuedBuses - free);
		if (busType && (Int(buses.size()) + queuedBuses >= 2 || (wanted >= 2 && !buses.empty())) &&
		    need >= 4 && money >= 3000 && barracks < 2)
			queueRushStructure(KINDOF_FS_BARRACKS, 2);
		Int recruited = 0;
		if (need > 0 && money >= 600)
			if (const ThingTemplate *rocket = buildableUnit("TunnelDefender", &queued))
			{
				const Int goal = min(need, max(1, barracks));
				// A factory with an active order for this template cannot take
				// another one; the allocator will pick another idle barracks.
				while (queued + recruited < goal && m_player->getMoney()->countMoney() >= 600)
				{
					if (!queueMaverickDefaultTeamUnit(rocket, FALSE)) break;
					++recruited;
				}
			}
		if (TheGlobalData->m_aiTrace && (!buses.empty() || queuedBuses))
			printf("GX_BUS_RECRUIT %u %d %d %d %d %d %d\n", now, me, need, queuedBuses, barracks, queued, recruited);
		return;
	}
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
		    o->isKindOf(KINDOF_DOZER) || o->isKindOf(KINDOF_HARVESTER) ||
		    (TheGameLogic->followsAIRules(AI_RULES_SPLIT_DEMO_RAID) && reservedDemoRaidUnit(o->getID())))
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

// Money crates on the map and supply crates that missed a drop zone are free money for whoever drives over them.
void AIPlayer::fetchCrates()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_FETCH_CRATES) || !m_baseCenterSet)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if ((now + 11 * m_player->getPlayerIndex()) % (2 * LOGICFRAMES_PER_SECOND) != 0)
		return;
	const Int me = m_player->getPlayerIndex();
	Object *crates[16];
	Int numCrates = 0;
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	for (Object *o = TheGameLogic->getFirstObject(); o && numCrates < 16; o = o->getNextObject())
	{
		if (o->isDestroyed() || !o->isKindOf(KINDOF_CRATE) || strstr(o->getTemplate()->getName().str(), "SalvageCrate") ||
		    !maverickKnowsAbout(o, me))
			continue;
		// Supply crates fall from beyond the map edge: only one lying on the ground inside the map.
		const Coord3D *p = o->getPosition();
		if (p->x < extent.lo.x + 30.0f || p->x > extent.hi.x - 30.0f || p->y < extent.lo.y + 30.0f || p->y > extent.hi.y - 30.0f ||
		    p->z > TheTerrainLogic->getGroundHeight(p->x, p->y) + 5.0f)
			continue;
		Real ours, theirs;
		localGroundPower(m_player, *o->getPosition(), 450.0f, &ours, &theirs);
		if (theirs <= 0.0f)
			crates[numCrates++] = o;
	}
	if (numCrates == 0)
		return;
	Object *fetcher[16] = {};
	Real fetchDist[16];
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || o->isContained() || !o->getAI() ||
		    (!o->isKindOf(KINDOF_VEHICLE) && !o->isKindOf(KINDOF_INFANTRY)) || o->isKindOf(KINDOF_AIRCRAFT) ||
		    o->isKindOf(KINDOF_DOZER) || o->isKindOf(KINDOF_HARVESTER) || o->isKindOf(KINDOF_DRONE) || isOilCapturer(o->getID()) ||
		    o->getID() == m_capturerID || isRadarVan(o->getTemplate()))
			continue;
		AIUpdateInterface *ai = o->getAI();
		for (Int c = 0; c < numCrates; ++c)
		{
			const Real d = wingDist(*crates[c]->getPosition(), *o->getPosition());
			if (ai->isMoving() && wingDist(*ai->getGoalPosition(), *crates[c]->getPosition()) < sqr(30.0f))
			{
				fetcher[c] = o;
				fetchDist[c] = -1.0f;
				continue;
			}
			if (!ai->isIdle() || d > sqr(1500.0f) || (fetcher[c] && (fetchDist[c] < 0.0f || d >= fetchDist[c])) ||
			    !TheAI->pathfinder()->clientSafeQuickDoesPathExist(ai->getLocomotorSet(), o->getPosition(), crates[c]->getPosition()))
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
			printf("GX_CRATE_FETCH %u %d %d %s %s %.0f %.0f\n", now, me, int(fetcher[c]->getID()), fetcher[c]->getTemplate()->getName().str(),
			       crates[c]->getTemplate()->getName().str(), at.x, at.y);
	}
}

// A transport about to die takes its passengers with it: let them out while they can still fight.
void AIPlayer::unloadDoomedTransports()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_DEFCON_NOTES))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if ((now + 5 * m_player->getPlayerIndex()) % (LOGICFRAMES_PER_SECOND / 2) != 0)
		return;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || !o->isKindOf(KINDOF_VEHICLE) ||
		    o->isKindOf(KINDOF_AIRCRAFT) || !o->getAI() || strstr(o->getTemplate()->getName().str(), "BattleBus"))
			continue;
		ContainModuleInterface *contain = o->getContain();
		const BodyModuleInterface *body = o->getBodyModule();
		if (!contain || contain->getContainCount() == 0 || contain->isGarrisonable() || contain->isTunnelContain() || !body ||
		    body->getHealth() >= 0.3f * body->getMaxHealth())
			continue;
		o->getAI()->aiEvacuate(FALSE, CMD_FROM_AI);
		if (TheGlobalData->m_aiTrace)
			printf("GX_TRANSPORT_BAILOUT %u %d %d %s %u\n", now, m_player->getPlayerIndex(), int(o->getID()),
			       o->getTemplate()->getName().str(), contain->getContainCount());
	}
}
