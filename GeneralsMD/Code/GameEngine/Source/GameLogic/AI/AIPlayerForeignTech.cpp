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

// AIPlayerForeignTech.cpp /////////////////////////////////////////////////////////////////////
// Stolen technology: crew empty vehicles, train a dozer at a captured Command Center or Supply
// Stash, build the other army's buildings with it and train its units there.
///////////////////////////////////////////////////////////////////////////////////////////////////

// GeneralsX @feature ClaudeCode 19/12/2026 Janis's tricks: Jarmen Kell snipes a dozer and an infantry
// takes it over, or Black Lotus captures a building that trains dozers. That dozer plants its own army's
// buildings in our base. A power plant comes first for GLA: without any power the engine builds at half
// speed (getEnergySupplyRatio is 0 with neither production nor consumption), so one power plant doubles
// GLA production. Nothing here keeps state, so saved games keep their format.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"
#include "Common/ActionManager.h"
#include "GameLogic/Module/BattlePlanUpdate.h"

using namespace MaverickAI;

namespace
{
// America, China or GLA: the generals share most of their army's buildings and units.
Int armyOf(const AsciiString &side)
{
	return side.startsWith("America") ? 1 : side.startsWith("China") ? 2 : side.startsWith("GLA") ? 3 : 0;
}
}

Bool AIPlayer::isForeign(const ThingTemplate *tmpl) const
{
	const Int army = armyOf(tmpl->getDefaultOwningSide());
	return army && army != armyOf(m_player->getSide());
}

// A unit one of our factories can train now whose name contains namePart, how many are queued, and
// whether any of our buildings offers it at all.
const ThingTemplate *AIPlayer::buildableUnit(const char *namePart, Int *queued, Bool *offered) const
{
	const ThingTemplate *found = nullptr;
	for (Object *f = TheGameLogic->getFirstObject(); f; f = f->getNextObject())
	{
		if (f->getControllingPlayer() != m_player || f->isEffectivelyDead() || f->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			continue;
		ProductionUpdateInterface *pu = f->getProductionUpdateInterface();
		const CommandSet *set = pu ? TheControlBar->findCommandSet(f->getCommandSetString()) : nullptr;
		for (Int i = 0; set && i < MAX_COMMANDS_PER_SET; ++i)
		{
			const CommandButton *button = set->getCommandButton(i);
			const ThingTemplate *unit = button ? button->getThingTemplate() : nullptr;
			if (!unit || button->getCommandType() != GUI_COMMAND_UNIT_BUILD || !strstr(unit->getName().str(), namePart))
				continue;
			if (offered)
				*offered = TRUE;
			if (queued)
				*queued += pu->countUnitTypeInQueue(unit);
			if (TheBuildAssistant->canMakeUnit(f, unit) == CANMAKE_OK)
				found = unit;
		}
	}
	return found;
}

// A vehicle whose crew Jarmen Kell shot belongs to nobody until an infantry climbs in.
void AIPlayer::manEmptyVehicles()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_HIT_AND_RUN) || !m_baseCenterSet)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if ((now + 17 * m_player->getPlayerIndex()) % (2 * LOGICFRAMES_PER_SECOND) != 0)
		return;
	const Int me = m_player->getPlayerIndex();
	// GeneralsX @bugfix ClaudeCode 20/12/2026 Janis: a crewed vehicle joins the team of the soldier who climbed in,
	// often a team of one, and drove alone into an enemy base. In the default team it joins the next attack wave.
	if (TheGameLogic->followsAIRules(AI_RULES_FIELD_FIXES))
		for (Object *v = TheGameLogic->getFirstObject(); v; v = v->getNextObject())
		{
			Team *team = v->getTeam();
			if (v->isEffectivelyDead() || v->getControllingPlayer() != m_player || !v->isKindOf(KINDOF_VEHICLE) ||
			    v->isKindOf(KINDOF_AIRCRAFT) || v->isKindOf(KINDOF_DOZER) || !v->getAI() || !team ||
			    team == m_player->getDefaultTeam() || !isForeign(v->getTemplate()))
				continue;
			Int others = 0;
			for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
				others += it.cur() != v && !it.cur()->isEffectivelyDead();
			if (others)
				continue;
			// GeneralsX @tweak Codex 20/12/2026 Preserve a successful attack by a surviving captured vehicle.
			if (TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES) && v->getAI()->getCurrentVictim())
			{
				Real ours, theirs;
				localGroundPower(m_player, *v->getPosition(), 500.0f, &ours, &theirs);
				if (theirs <= ours)
					continue;
			}
			v->setTeam(m_player->getDefaultTeam());
			v->getAI()->aiIdle(CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_CREWTEAM %u %d %d %s\n", now, me, int(v->getID()), v->getTemplate()->getName().str());
		}
	for (Object *v = TheGameLogic->getFirstObject(); v; v = v->getNextObject())
	{
		// Drones of a dead owner count as unmanned too, but nobody can crew them.
		if (v->isEffectivelyDead() || !v->isKindOf(KINDOF_VEHICLE) || v->isKindOf(KINDOF_DRONE) ||
		    !v->isDisabledByType(DISABLED_UNMANNED) || !maverickKnowsAbout(v, me))
			continue;
		const Bool recoverBus = TheGameLogic->followsAIRules(AI_RULES_FAST_RAID_CREWS) &&
		    m_player->getSide().startsWith("GLA") && strstr(v->getTemplate()->getName().str(), "BattleBus");
		if (recoverBus)
		{
			Real ours, theirs;
			localGroundPower(m_player, *v->getPosition(), 400.0f, &ours, &theirs);
			if (ours < theirs * 1.25f) continue;
		}
		else if (armedValueNear(*v->getPosition(), 300.0f, FALSE) > 0) continue;
		Bool claimed = FALSE;
		Object *crew = nullptr;
		Real nearest = sqr(600.0f);
		for (Object *o = TheGameLogic->getFirstObject(); o && !claimed; o = o->getNextObject())
		{
			if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || o->isContained() || !o->getAI() ||
			    !o->isKindOf(KINDOF_INFANTRY))
				continue;
			if (o->getAI()->getEnterTarget() == v)
			{
				claimed = TRUE;
				break;
			}
			// Heroes, capturers and thieves have their own jobs.
			if ((!o->getAI()->isIdle() && !(recoverBus && wingDist(*o->getPosition(), *v->getPosition()) < sqr(250.0f))) || o->isKindOf(KINDOF_HERO) || o->isKindOf(KINDOF_REJECT_UNMANNED) || o->getID() == m_capturerID ||
			    o->getID() == m_hijackerID || isOilCapturer(o->getID()) || o->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
				continue;
			const Real d = wingDist(*o->getPosition(), *v->getPosition());
			if (d < nearest && TheActionManager->canEnterObject(o, v, CMD_FROM_AI, CHECK_CAPACITY))
			{
				nearest = d;
				crew = o;
			}
		}
		if (claimed || !crew)
			continue;
		crew->getAI()->aiEnter(v, CMD_FROM_AI);
		if (TheGlobalData->m_aiTrace)
			printf("GX_CREW %u %d %d %d %s\n", now, me, int(crew->getID()), int(v->getID()), v->getTemplate()->getName().str());
	}
}

// GeneralsX @feature ClaudeCode 22/12/2026 Janis: another army's Command Center opens all of its technology, worth its
// price only with plenty of money to spare. On maps of four players and more, where captures come more often, a
// little less is enough.
static Bool spareForHq(const Player *me, const ThingTemplate *hq)
{
	Int players = 0;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *p = ThePlayerList->getNthPlayer(i);
		if (p->isPlayableSide() && p->isPlayerActive())
			++players;
	}
	return Int(me->getMoney()->countMoney()) >= hq->calcCostToBuild(me) + (players >= 4 ? 3000 : 6000);
}

void AIPlayer::doForeignTech()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_HIT_AND_RUN) || !m_baseCenterSet)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if ((now + 19 * m_player->getPlayerIndex()) % (3 * LOGICFRAMES_PER_SECOND) != 0)
		return;
	const Int me = m_player->getPlayerIndex();
	const Int cash = m_player->getMoney()->countMoney();
	// GLA has no power at all and builds at half speed; others only care once they run short.
	const Energy *energy = m_player->getEnergy();
	const Bool forecast = TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES);
	Int pendingPower = 0, pendingDemand = 0, reserve = 0;
	if (forecast)
		for (Object *site = TheGameLogic->getFirstObject(); site; site = site->getNextObject())
		{
			if (site->getControllingPlayer() != m_player || site->isEffectivelyDead() || !site->isKindOf(KINDOF_STRUCTURE)) continue;
			const Int power = site->getTemplate()->getEnergyProduction();
			if (site->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			{
				if (power > 0) pendingPower += power;
				else pendingDemand -= power;
			}
			if (power > 0 && cash >= 5000 && energy->getConsumption() >= 10)
				reserve = max(reserve, power + site->getTemplate()->getEnergyBonus());
		}
	auto projectedPower = [&]() { return energy->getProduction() + pendingPower - energy->getConsumption() - pendingDemand; };

	// Janis: the foreign worker only puts the sites down, which takes money and a moment, and moves on;
	// our own workers at home finish them (any worker of ours may finish another army's building).
	const Bool sites = TheGameLogic->followsAIRules(AI_RULES_FOREIGN_SITES);
	const Bool homeSites = TheGameLogic->followsAIRules(AI_RULES_STOLEN_DOZER_SITES);
	Int ownWorkers = 0;
	if (homeSites)
		for (Object *d = TheGameLogic->getFirstObject(); d; d = d->getNextObject())
			ownWorkers += d->getControllingPlayer() == m_player && !d->isEffectivelyDead() && d->isKindOf(KINDOF_DOZER) &&
			    !isForeign(d->getTemplate());
	Int unfinished = 0;
	if (sites)
	{
		auto beingBuilt = [this](const Object *site) {
			for (Object *d = TheGameLogic->getFirstObject(); d; d = d->getNextObject())
			{
				DozerAIInterface *dz = d->getControllingPlayer() == m_player && !d->isEffectivelyDead() && d->getAI() ?
				    d->getAI()->getDozerAIInterface() : nullptr;
				if (dz && dz->getCurrentTask() == DOZER_TASK_BUILD && dz->getTaskTarget(DOZER_TASK_BUILD) == site->getID())
					return TRUE;
			}
			return FALSE;
		};
		for (Object *site = TheGameLogic->getFirstObject(); site; site = site->getNextObject())
		{
			if (site->getControllingPlayer() != m_player || site->isEffectivelyDead() || !site->isKindOf(KINDOF_STRUCTURE) ||
			    !site->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || !isForeign(site->getTemplate()))
				continue;
			++unfinished;
			if (beingBuilt(site))
				continue;
			Object *finisher = nullptr;
			for (Object *d = TheGameLogic->getFirstObject(); d; d = d->getNextObject())
			{
				DozerAIInterface *dz = d->getControllingPlayer() == m_player && !d->isEffectivelyDead() && !d->isDisabled() &&
				    d->getID() != m_scudWorker && (!isForeign(d->getTemplate()) || (homeSites && !ownWorkers)) && d->getAI() ?
				    d->getAI()->getDozerAIInterface() : nullptr;
				if (dz && d->getAI()->isIdle() && !dz->isAnyTaskPending() &&
				    (!finisher || wingDist(*d->getPosition(), *site->getPosition()) < wingDist(*finisher->getPosition(), *site->getPosition())))
					finisher = d;
			}
			// GeneralsX @feature ClaudeCode 22/12/2026 Janis: a worker always finishes what the foreign Dozer laid out.
			// With none idle, the nearest one that is not building takes it (one repairing or on its way somewhere).
			if (!finisher && homeSites)
				for (Object *d = TheGameLogic->getFirstObject(); d; d = d->getNextObject())
				{
					DozerAIInterface *dz = d->getControllingPlayer() == m_player && !d->isEffectivelyDead() && !d->isDisabled() &&
					    d->getID() != m_scudWorker && !isForeign(d->getTemplate()) && !d->isKindOf(KINDOF_HARVESTER) && d->getAI() ?
					    d->getAI()->getDozerAIInterface() : nullptr;
					if (dz && dz->getCurrentTask() != DOZER_TASK_BUILD && dz->getTaskTarget(DOZER_TASK_BUILD) == INVALID_ID &&
					    (!finisher || wingDist(*d->getPosition(), *site->getPosition()) < wingDist(*finisher->getPosition(), *site->getPosition())))
						finisher = d;
				}
			if (finisher && TheActionManager->canResumeConstructionOf(finisher, site, CMD_FROM_AI))
			{
				finisher->getAI()->aiResumeConstruction(site, CMD_FROM_AI);
				if (TheGlobalData->m_aiTrace)
					printf("GX_FOREIGN_FINISH %u %d %d %s %d\n", now, me, int(finisher->getID()), site->getTemplate()->getName().str(), int(site->getID()));
			}
		}
	}

	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ||
		    o->isDisabled() || !isForeign(o->getTemplate()))
			continue;
		const CommandSet *set = TheControlBar->findCommandSet(o->getCommandSetString());
		if (!set)
			continue;

		// A foreign dozer that has nothing to do builds what its army has and we do not.
		AIUpdateInterface *ai = o->getAI();
		DozerAIInterface *dozer = ai ? ai->getDozerAIInterface() : nullptr;
		if (dozer)
		{
			// From the sites rules it also leaves a site it is building for the next one, two at most at a time.
			const Bool placing = sites && dozer->getCurrentTask() == DOZER_TASK_BUILD && unfinished < 2;
			if (!placing && (dozer->isAnyTaskPending() || !ai->isIdle()))
				continue;
			// It no longer waits at its own site, so the two at a time count for the idle Dozer too.
			if (homeSites && ownWorkers && unfinished >= 2)
				continue;
			const ThingTemplate *best = nullptr;
			Int bestRank = 0;
			for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
			{
				const CommandButton *button = set->getCommandButton(i);
				const ThingTemplate *s = button ? button->getThingTemplate() : nullptr;
				if (!s || button->getCommandType() != GUI_COMMAND_DOZER_CONSTRUCT || s->calcCostToBuild(m_player) + 300 > cash ||
				    TheBuildAssistant->canMakeUnit(o, s) != CANMAKE_OK)
					continue;
				Int own = 0;
				m_player->countObjectsByThingTemplate(1, &s, TRUE, &own, FALSE);
				// Janis: the later technology first. The army's own power plant opens its Supply Center, that the
				// War Factory, that the Strategy Center; barracks and base defenses only later, when money is plentiful.
				const Bool later = s->calcCostToBuild(m_player) + 2500 <= cash;
				// The Air Force Supply Center is also a power plant: count it as supply.
				const Bool supply = s->isKindOf(KINDOF_FS_SUPPLY_CENTER) || s->isKindOf(KINDOF_CASH_GENERATOR);
				const Bool wantPower = forecast ? projectedPower() <= 0 || projectedPower() < reserve :
				    energy->getProduction() <= energy->getConsumption();
				// Captured builders may replenish an existing power plant type, not just unlock it once.
				const Int p = s->getEnergyProduction();
				if (forecast && p < 0 && projectedPower() + p < 0) continue;
				const Bool morePower = forecast && p > 0 && !supply && wantPower && !pendingPower;
				const Int rank = morePower ? 11 : own ? 0 :
				    s->isKindOf(KINDOF_FS_POWER) && !supply && wantPower ? 8 :
				    s->isKindOf(KINDOF_FS_WARFACTORY) ? 7 :
				    s->isKindOf(KINDOF_FS_STRATEGY_CENTER) || s->isKindOf(KINDOF_FS_TECHNOLOGY) ? 6 :
				    supply ? 5 :
				    !sites ? (s->isKindOf(KINDOF_FS_POWER) && !supply ? 0 : s->isKindOf(KINDOF_FS_AIRFIELD) ? 4 : s->isKindOf(KINDOF_FS_BARRACKS) ? 3 :
				              s->isKindOf(KINDOF_COMMANDCENTER) || !later ? 0 : 1) :	// 1.6.6
				    s->isKindOf(KINDOF_FS_POWER) && !supply ? 4 :	// even with power enough: it opens the Supply Center
				    s->isKindOf(KINDOF_FS_AIRFIELD) ? 3 :
				    !later ? 0 :
				    s->isKindOf(KINDOF_FS_BARRACKS) ? 2 : 1;
				// Janis: first that army's Command Center, then its power plant. With the home sites rules the Command
				// Center only with money to spare, the power plant first.
				const Int siteRank = !sites || own ? rank :
				    s->isKindOf(KINDOF_COMMANDCENTER) ? (homeSites && !spareForHq(m_player, s) ? rank : 10) :
				    s->isKindOf(KINDOF_FS_POWER) && !supply ? 9 :
				    s->isKindOf(KINDOF_FS_BASE_DEFENSE) ? (later ? 1 : 0) :	// Patriot and Firebase also count as technology
				    rank;
				if (siteRank > bestRank)
				{
					best = s;
					bestRank = siteRank;
				}
			}
			if (best && digTunnelNear(o, best, m_baseCenter, 220.0f, 520.0f))
			{
				// GeneralsX @feature ClaudeCode 22/12/2026 Janis: the foreign Dozer does not drive to its site; a worker of
				// ours finishes it, and the Dozer is free for the next one. Without a worker of our own it builds itself.
				if (homeSites && ownWorkers)
					dozer->cancelTask(DOZER_TASK_BUILD);
				if (TheGlobalData->m_aiTrace)
					printf("GX_FOREIGN_BUILD %u %d %d %s\n", now, me, int(o->getID()), best->getName().str());
				m_strategy = "Foreign tech";
				if (forecast)
				{
					const Int p = best->getEnergyProduction();
					if (p > 0) pendingPower += p;
					else pendingDemand -= p;
				}
				++unfinished;
			}
			continue;
		}

		// A US Strategy Center of ours: Search and Destroy, the range plan (Janis: what usually worked best).
		if (o->isKindOf(KINDOF_FS_STRATEGY_CENTER) && !TheGameLogic->followsAIRules(AI_RULES_BATTLE_PLANS) &&
		    !m_player->getBattlePlansActiveSpecific(PLANSTATUS_SEARCHANDDESTROY))
		{
			for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
			{
				const CommandButton *button = set->getCommandButton(i);
				if (button && button->getCommandType() == GUI_COMMAND_SPECIAL_POWER && button->getSpecialPowerTemplate() &&
				    button->getSpecialPowerTemplate()->getSpecialPowerType() == SPECIAL_CHANGE_BATTLE_PLANS &&
				    BitIsSet(button->getOptions(), OPTION_THREE))
				{
					o->doCommandButton(button, CMD_FROM_AI);
					if (TheGlobalData->m_aiTrace)
						printf("GX_FOREIGN_PLAN %u %d %d search-and-destroy\n", now, me, int(o->getID()));
					break;
				}
			}
		}

		ProductionUpdateInterface *pu = o->getProductionUpdateInterface();
		if (!pu || pu->getProductionCount() > 0)
			continue;
		// A captured Command Center or Supply Stash trains one dozer of its army.
		const ThingTemplate *dozerType = nullptr;
		const ThingTemplate *bestUnit = nullptr;
		Int bestCost = 0;
		for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
		{
			const CommandButton *button = set->getCommandButton(i);
			const ThingTemplate *u = button ? button->getThingTemplate() : nullptr;
			if (!u || button->getCommandType() != GUI_COMMAND_UNIT_BUILD || TheBuildAssistant->canMakeUnit(o, u) != CANMAKE_OK)
				continue;
			const Int cost = u->calcCostToBuild(m_player);
			if (u->isKindOf(KINDOF_DOZER))
			{
				Int own = 0;
				m_player->countObjectsByThingTemplate(1, &u, TRUE, &own, FALSE);
				if (!own && cash >= cost + 300)
					dozerType = u;
				continue;
			}
			// Then its best fighters while the money lasts.
			if (!u->isKindOf(KINDOF_CAN_ATTACK) || u->isKindOf(KINDOF_HARVESTER) || u->isKindOf(KINDOF_AIRCRAFT) ||
			    u->isKindOf(KINDOF_HERO) || cash < cost + 1500 || cost <= bestCost)
				continue;
			bestUnit = u;
			bestCost = cost;
		}
		const ThingTemplate *train = dozerType ? dozerType : bestUnit;
		if (train && pu->queueCreateUnit(train, pu->requestUniqueUnitID()) && TheGlobalData->m_aiTrace)
			printf("GX_FOREIGN_TRAIN %u %d %d %s %s\n", now, me, int(o->getID()), o->getTemplate()->getName().str(), train->getName().str());
	}
}

// GeneralsX @feature ClaudeCode 22/12/2026 Codex's 24 paired Hijacker games: 7 of 16 stolen Dozers were destroyed
// again, all five on Tournament Desert against USA. A stolen Dozer stops where it was taken, usually in the enemy
// base, and waited there until doForeignTech had money for a building. Now it leaves at once: out of reach of the
// known guns first, then home round them. At home doForeignTech gives it work as before.
void AIPlayer::bringStolenDozersHome()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_HIJACK_KEEP_DOZER) || !m_baseCenterSet)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if ((now + 7 * m_player->getPlayerIndex()) % (LOGICFRAMES_PER_SECOND / 2) != 0)
		return;
	// From the home sites rules home is the base itself: beside a forward building of ours the Dozer sat idle at the
	// front until money came for its next building, and was killed there.
	const Bool baseOnly = TheGameLogic->followsAIRules(AI_RULES_STOLEN_DOZER_SITES);
	for (Object *d = TheGameLogic->getFirstObject(); d; d = d->getNextObject())
	{
		AIUpdateInterface *ai = d->getAI();
		if (d->getControllingPlayer() != m_player || d->isEffectivelyDead() || !d->isKindOf(KINDOF_DOZER) || !ai || d->isDisabled() ||
		    !isForeign(d->getTemplate()) || !ai->isIdle() ||
		    (baseOnly ? wingDist(*d->getPosition(), m_baseCenter) < sqr(1.5f * m_baseRadius) : ownGround(*d->getPosition())))
			continue;
		const Coord3D &at = *d->getPosition();
		layHomeSites(d);
		Coord3D out;
		if ((m_influence.enemyAt(at.x, at.y) > 0.0f || armedValueNear(at, 400.0f, FALSE) > 0) && fallbackPoint(d, m_baseCenter, &out))
		{
			ai->aiMoveToPosition(&out, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_STOLEN_DOZER_OUT %u %d %d %.0f %.0f\n", now, m_player->getPlayerIndex(), int(d->getID()), out.x, out.y);
			continue;
		}
		routeMove(d, m_baseCenter);
		if (TheGlobalData->m_aiTrace)
			printf("GX_STOLEN_DOZER_HOME %u %d %d %.0f %.0f\n", now, m_player->getPlayerIndex(), int(d->getID()), at.x, at.y);
	}
}

// GeneralsX @feature ClaudeCode 22/12/2026 Janis: a stolen Dozer lays out its army's power plant at home before it
// leaves, and with money to spare its Command Center too. A site exists from the moment it is laid out, so our own
// workers finish it whether the Dozer gets home or is destroyed on the way. The Dozer then drops the build order and
// takes the safe way home instead of driving straight to the site.
Bool AIPlayer::layHomeSites(Object *dozer)
{
	if (!TheGameLogic->followsAIRules(AI_RULES_STOLEN_DOZER_SITES))
		return FALSE;
	const CommandSet *set = TheControlBar->findCommandSet(dozer->getCommandSetString());
	DozerAIInterface *dz = dozer->getAI() ? dozer->getAI()->getDozerAIInterface() : nullptr;
	if (!set || !dz)
		return FALSE;
	const ThingTemplate *plant = nullptr, *hq = nullptr;
	for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
	{
		const CommandButton *button = set->getCommandButton(i);
		const ThingTemplate *s = button ? button->getThingTemplate() : nullptr;
		if (!s || button->getCommandType() != GUI_COMMAND_DOZER_CONSTRUCT || TheBuildAssistant->canMakeUnit(dozer, s) != CANMAKE_OK)
			continue;
		if (s->isKindOf(KINDOF_COMMANDCENTER))
			hq = s;
		else if (s->isKindOf(KINDOF_FS_POWER) && !s->isKindOf(KINDOF_FS_SUPPLY_CENTER) && !s->isKindOf(KINDOF_CASH_GENERATOR) &&
		         s->getEnergyProduction() > 0)
			plant = s;
	}
	auto owned = [this](const ThingTemplate *t) {
		Int count = 0;
		m_player->countObjectsByThingTemplate(1, &t, TRUE, &count, FALSE);
		return count;
	};
	const UnsignedInt now = TheGameLogic->getFrame();
	Bool placed = FALSE;
	for (const ThingTemplate *site : { plant, hq })
	{
		if (!site || owned(site) || (site == hq && !spareForHq(m_player, hq)) ||
		    Int(m_player->getMoney()->countMoney()) < site->calcCostToBuild(m_player) + 300 ||
		    !digTunnelNear(dozer, site, m_baseCenter, 220.0f, 520.0f))
			continue;
		placed = TRUE;
		if (TheGlobalData->m_aiTrace)
			printf("GX_STOLEN_DOZER_SITE %u %d %d %s %u\n", now, m_player->getPlayerIndex(), int(dozer->getID()),
			       site->getName().str(), m_player->getMoney()->countMoney());
	}
	if (placed)
		dz->cancelTask(DOZER_TASK_BUILD);
	return placed;
}

// GeneralsX @feature ClaudeCode 19/12/2026 Janis: GLA steals dozers with a Hijacker from the barracks, easier
// than with Jarmen Kell. One at a time, once an enemy dozer is known; doHijack sends it.
Bool AIPlayer::useWalkingHijack() const
{
	if (!TheGameLogic->followsAIRules(AI_RULES_WALK_HIJACK) || m_player->getSide()!="GLAStealthGeneral" ||
	    gameOpening()!=OPENING_HIJACK_RUSH || !soleEnemyHasDozers()) return FALSE;
	if (!TheGameLogic->followsAIRules(AI_RULES_RAID_PROFILE))
		return !TheGameLogic->followsAIRules(AI_RULES_TEST_TRANSPORT_SAFETY);
	// Nearby enemies can be reached before the opportunity disappears.
	// Longer starts still use a properly supported Technical.
	for (Int i=0;i<ThePlayerList->getPlayerCount();++i)
	{
		Player *p=ThePlayerList->getNthPlayer(i);
		Coord3D start;
		if (p && p!=m_player && p->isPlayableSide() && p->isPlayerActive() &&
		    m_player->getRelationship(p->getDefaultTeam())==ENEMIES &&
		    maverickStartPositionLoc(p->getMpStartIndex(),&start))
			return wingDist(start,m_baseCenter)<sqr(2200.0f);
	}
	return FALSE;
}

void AIPlayer::trainHijacker()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_HIJACK_DOZERS) || !m_baseCenterSet || !m_player->getSide().startsWith("GLA"))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	// GeneralsX @feature ClaudeCode 20/12/2026 Janis: America and China start with vehicle dozers, so against one of them
	// alone a hijacker is trained early and waits outside its base. Tested: in 1v1 it cost the AI far fewer command centers;
	// in team games the early 400 rarely found a dozer, so there it still waits until one has been seen.
	const Bool early = soleEnemyHasDozers();
	if (useWalkingHijack() && now<180u*second) return; // the dedicated opening owns this order
	if (now < (early ? 90u : 240u) * second || (now + 23 * m_player->getPlayerIndex()) % (15 * second) != 0 ||
	    m_player->getMoney()->countMoney() < (early ? 600 : 1200))
		return;
	const Int me = m_player->getPlayerIndex();
	Bool dozerKnown = early;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead())
			continue;
		if (o->getControllingPlayer() == m_player && o->isKindOf(KINDOF_INFANTRY) && strstr(o->getTemplate()->getName().str(), "Hijacker"))
			return;
		dozerKnown = dozerKnown || (o->isKindOf(KINDOF_DOZER) && o->isKindOf(KINDOF_VEHICLE) &&
		    m_player->getRelationship(o->getTeam()) == ENEMIES && maverickKnowsAbout(o, me));
	}
	Int queued = 0;
	const ThingTemplate *hijacker = dozerKnown ? buildableUnit("Hijacker", &queued) : nullptr;
	if (hijacker && !queued && queueMaverickDefaultTeamUnit(hijacker, FALSE) && TheGlobalData->m_aiTrace)
		printf("GX_HIJACK_TRAIN %u %d\n", now, me);
}

// TRUE when the only enemy army left is America or China, which start with vehicle dozers.
Bool AIPlayer::soleEnemyHasDozers() const
{
	Int enemies = 0;
	Bool dozers = FALSE;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p || p == m_player || !p->isPlayerActive() || !p->isPlayableSide() || m_player->getRelationship(p->getDefaultTeam()) != ENEMIES)
			continue;
		++enemies;
		dozers = p->getSide().startsWith("America") || p->getSide().startsWith("China");
	}
	return enemies == 1 && dozers;
}

// Where an idle hijacker waits in a 1v1: outside the enemy base, on our side of it.
Bool AIPlayer::hijackerLurkSpot(Coord3D *spot) const
{
	Bool found = FALSE;
	Real best = 0.0f;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		Coord3D start;
		if (!p || p == m_player || !p->isPlayerActive() || !p->isPlayableSide() || m_player->getRelationship(p->getDefaultTeam()) != ENEMIES ||
		    !(p->getSide().startsWith("America") || p->getSide().startsWith("China")) || !maverickStartPositionLoc(p->getMpStartIndex(), &start))
			continue;
		const Real d = wingDist(start, m_baseCenter);
		if (found && d >= best)
			continue;
		found = TRUE;
		best = d;
		*spot = maverickComputeOffsetToward(start, m_baseCenter, 550.0f);
		spot->z = TheTerrainLogic->getGroundHeight(spot->x, spot->y);
	}
	return found;
}

// Where a hidden Hijacker waits while our army is home: at the edge of our base, toward the nearest enemy, where
// attackers and passing vehicles come by.
Bool AIPlayer::hijackerAmbushSpot(Coord3D *spot) const
{
	Bool found = FALSE;
	Real best = 0.0f;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		Coord3D start;
		if (!p || p == m_player || !p->isPlayerActive() || !p->isPlayableSide() || m_player->getRelationship(p->getDefaultTeam()) != ENEMIES ||
		    !maverickStartPositionLoc(p->getMpStartIndex(), &start))
			continue;
		const Real d = wingDist(start, m_baseCenter);
		if (found && d >= best)
			continue;
		found = TRUE;
		best = d;
		*spot = maverickComputeOffsetToward(m_baseCenter, start, min(m_baseRadius + 300.0f, 0.4f * sqrtf(d)));
		spot->z = TheTerrainLogic->getGroundHeight(spot->x, spot->y);
	}
	return found;
}

// Ground a hidden Hijacker may cross later in the game: our own base under attack, or open land with no known
// enemy building near.
Bool AIPlayer::openGround(const Coord3D &at) const
{
	if (ownGround(at))
		return TRUE;
	const Int me = m_player->getPlayerIndex();
	// Beside an army of ours the guards are busy with it.
	Int company = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o && company < 3; o = o->getNextObject())
		if (o->getControllingPlayer() == m_player && !o->isEffectivelyDead() && o->isKindOf(KINDOF_CAN_ATTACK) && !o->isKindOf(KINDOF_STRUCTURE) &&
		    !o->isKindOf(KINDOF_AIRCRAFT) && !o->isKindOf(KINDOF_DOZER) && wingDist(*o->getPosition(), at) < sqr(350.0f))
			++company;
	if (company >= 3)
		return TRUE;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->isKindOf(KINDOF_STRUCTURE) && !o->isEffectivelyDead() && m_player->getRelationship(o->getTeam()) == ENEMIES &&
		    maverickKnowsAbout(o, me) && wingDist(*o->getPosition(), at) < sqr(450.0f))
			return FALSE;
	return TRUE;
}

// Our base, or the ground beside one of our buildings out in the field, such as an oil derrick.
Bool AIPlayer::ownGround(const Coord3D &at) const
{
	if (wingDist(at, m_baseCenter) < sqr(m_baseRadius * 1.5f))
		return TRUE;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->getControllingPlayer() == m_player && o->isKindOf(KINDOF_STRUCTURE) && !o->isEffectivelyDead() &&
		    wingDist(*o->getPosition(), at) < sqr(350.0f))
			return TRUE;
	return FALSE;
}

// Behind the biggest group of our combat units out in the field, four at least: on their side toward home.
Bool AIPlayer::hijackerEscortSpot(const Object *thief, Coord3D *spot) const
{
	Object *units[64];
	Int count = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o && count < 64; o = o->getNextObject())
		if (o != thief && o->getControllingPlayer() == m_player && !o->isEffectivelyDead() && !o->isContained() && o->isKindOf(KINDOF_CAN_ATTACK) &&
		    !o->isKindOf(KINDOF_STRUCTURE) && !o->isKindOf(KINDOF_AIRCRAFT) && !o->isKindOf(KINDOF_DOZER) &&
		    wingDist(*o->getPosition(), m_baseCenter) > sqr(m_baseRadius * 2.0f))
			units[count++] = o;
	Int bestGroup = 0;
	const Object *lead = nullptr;
	for (Int i = 0; i < count; ++i)
	{
		Int group = 0;
		for (Int j = 0; j < count; ++j)
			if (wingDist(*units[i]->getPosition(), *units[j]->getPosition()) < sqr(300.0f))
				++group;
		if (group > bestGroup)
		{
			bestGroup = group;
			lead = units[i];
		}
	}
	if (!lead || bestGroup < 4)
		return FALSE;
	*spot = maverickComputeOffsetToward(*lead->getPosition(), m_baseCenter, 120.0f);
	spot->z = TheTerrainLogic->getGroundHeight(spot->x, spot->y);
	return TRUE;
}
