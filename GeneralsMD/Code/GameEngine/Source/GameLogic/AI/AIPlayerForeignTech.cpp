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
	for (Object *v = TheGameLogic->getFirstObject(); v; v = v->getNextObject())
	{
		// Drones of a dead owner count as unmanned too, but nobody can crew them.
		if (v->isEffectivelyDead() || !v->isKindOf(KINDOF_VEHICLE) || v->isKindOf(KINDOF_DRONE) ||
		    !v->isDisabledByType(DISABLED_UNMANNED) || !maverickKnowsAbout(v, me) || armedValueNear(*v->getPosition(), 300.0f, FALSE) > 0)
			continue;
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
			if (!o->getAI()->isIdle() || o->isKindOf(KINDOF_HERO) || o->isKindOf(KINDOF_REJECT_UNMANNED) || o->getID() == m_capturerID ||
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
	const Bool wantPower = energy->getProduction() <= energy->getConsumption();

	// Janis: the foreign worker only puts the sites down, which takes money and a moment, and moves on;
	// our own workers at home finish them (any worker of ours may finish another army's building).
	const Bool sites = TheGameLogic->followsAIRules(AI_RULES_FOREIGN_SITES);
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
				    d->getID() != m_scudWorker && !isForeign(d->getTemplate()) && d->getAI() ? d->getAI()->getDozerAIInterface() : nullptr;
				if (dz && d->getAI()->isIdle() && !dz->isAnyTaskPending() &&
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
				const Int rank = own ? 0 :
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
				// Janis: first that army's Command Center, then its power plant.
				const Int siteRank = !sites || own ? rank :
				    s->isKindOf(KINDOF_COMMANDCENTER) ? 10 :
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
				if (TheGlobalData->m_aiTrace)
					printf("GX_FOREIGN_BUILD %u %d %d %s\n", now, me, int(o->getID()), best->getName().str());
				m_strategy = "Foreign tech";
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

// GeneralsX @feature ClaudeCode 19/12/2026 Janis: GLA steals dozers with a Hijacker from the barracks, easier
// than with Jarmen Kell. One at a time, once an enemy dozer is known; doHijack sends it.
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
