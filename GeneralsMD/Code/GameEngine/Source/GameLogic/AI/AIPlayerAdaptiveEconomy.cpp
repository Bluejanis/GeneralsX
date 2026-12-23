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

// AIPlayerAdaptiveEconomy.cpp /////////////////////////////////////////////////////////////////
// Spending plan of the adaptive AI.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"
#include "Common/Upgrade.h"
#include "GameLogic/Module/OverchargeBehavior.h"
#include "GameLogic/Module/UpgradeModule.h"

using namespace MaverickAI;

// GeneralsX @feature ClaudeCode 22/12/2026 A builder of ours with nothing to do, that could put a building down now.
Bool AIPlayer::idleBuilder() const
{
	for (Object *d = TheGameLogic->getFirstObject(); d; d = d->getNextObject())
	{
		if (d->getControllingPlayer() != m_player || d->isEffectivelyDead() || !d->isKindOf(KINDOF_DOZER) || d->isDisabled() ||
		    d->getID() == m_scudWorker || isForeign(d->getTemplate()) || !d->getAI())
			continue;
		DozerAIInterface *dozer = d->getAI()->getDozerAIInterface();
		if (dozer && d->getAI()->isIdle() && !dozer->isAnyTaskPending())
			return TRUE;
	}
	return FALSE;
}

// GeneralsX @feature ClaudeCode 22/12/2026 Janis: short power slows production and switches off defenses and
// superweapons. While a builder is free and the power, counting plants under construction, falls short, the price
// of the cheapest power plant is kept from the units. GLA has no power of its own to keep.
Int AIPlayer::powerPlantHold() const
{
	const Energy *energy = m_player->getEnergy();
	if (!TheGameLogic->followsAIRules(AI_RULES_INCOME_WITH_ARMY) || m_player->getSide().startsWith("GLA") ||
	    energy->getConsumption() < 10)
		return 0;
	Int pending = 0, demand = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || !o->isKindOf(KINDOF_STRUCTURE) ||
		    !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			continue;
		const Int power = o->getTemplate()->getEnergyProduction();
		if (power > 0) pending += power;
		else demand -= power;
	}
	if (pending > 0 || energy->getProduction() - energy->getConsumption() - demand >= 0 || !idleBuilder())
		return 0;
	Int cheapest = 0;
	for (const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate())
	{
		if (!t->isKindOf(KINDOF_FS_POWER) || t->isKindOf(KINDOF_CASH_GENERATOR) || t->isKindOf(KINDOF_FS_SUPPLY_CENTER) ||
		    t->getEnergyProduction() <= 0 || !m_player->canBuild(t))
			continue;
		const Int cost = t->calcCostToBuild(m_player);
		if (cost > 0 && (!cheapest || cost < cheapest))
			cheapest = cost;
	}
	return cheapest;
}

// GeneralsX @feature ClaudeCode 22/12/2026 Janis: power plant upgrades help too. The USA Control Rods give a plant more
// power for less than a new one; the Chinese reactor's Overcharge bridges a shortage until a new plant stands, and is
// switched off again once the power suffices without it, as it wears the reactor down.
void AIPlayer::tendPowerPlants()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_INCOME_WITH_ARMY) || TheGameLogic->isInSinglePlayerGame())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if ((now + 11 * m_player->getPlayerIndex()) % (2 * LOGICFRAMES_PER_SECOND) != 0)
		return;
	const Energy *energy = m_player->getEnergy();
	if (energy->getConsumption() == 0)
		return;
	const Int me = m_player->getPlayerIndex();
	static const NameKeyType powerPlantUpgrade = NAMEKEY("PowerPlantUpgrade");
	Bool upgraded = FALSE, toggled = FALSE;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || !o->isKindOf(KINDOF_FS_POWER) ||
		    o->isKindOf(KINDOF_CASH_GENERATOR) || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ||
		    o->testStatus(OBJECT_STATUS_SOLD) || o->isDisabled())
			continue;
		const Int surplus = energy->getProduction() - energy->getConsumption();
		for (BehaviorModule **module = o->getBehaviorModules(); *module && !toggled; ++module)
		{
			OverchargeBehaviorInterface *overcharge = (*module)->getOverchargeBehaviorInterface();
			if (!overcharge)
				continue;
			const BodyModuleInterface *body = o->getBodyModule();
			const Bool healthy = body && body->getHealth() >= 0.75f * body->getMaxHealth();
			const Bool on = overcharge->isOverchargeActive();
			if (on == (surplus - (on ? o->getTemplate()->getEnergyBonus() : 0) < 0 && healthy))
				continue;
			overcharge->enable(!on);
			toggled = TRUE;
			if (TheGlobalData->m_aiTrace)
				printf("GX_OVERCHARGE %u %d %d %d %d\n", now, me, int(o->getID()), int(!on), surplus);
		}
		ProductionUpdateInterface *pu = o->getProductionUpdateInterface();
		const CommandSet *set = TheControlBar->findCommandSet(o->getCommandSetString());
		if (upgraded || !pu || !set || pu->getProductionCount() > 0 || energy->getConsumption() < 10)
			continue;
		const UnsignedInt cash = m_player->getMoney()->countMoney();
		for (Int i = 0; i < MAX_COMMANDS_PER_SET && !upgraded; ++i)
		{
			const CommandButton *button = set->getCommandButton(i);
			const UpgradeTemplate *upgrade = button && button->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE ? button->getUpgradeTemplate() : nullptr;
			if (!upgrade || o->hasUpgrade(upgrade) || cash < UnsignedInt(upgrade->calcCostToBuild(m_player)) + (surplus < 0 ? 0u : 1000u))
				continue;
			// Only an upgrade that raises the plant's power: the Chinese plant also offers the Mines.
			Bool morePower = FALSE;
			for (BehaviorModule **module = o->getBehaviorModules(); *module && !morePower; ++module)
				morePower = (*module)->getModuleNameKey() == powerPlantUpgrade && (*module)->getUpgrade() &&
				    (*module)->getUpgrade()->wouldUpgrade(upgrade->getUpgradeMask());
			if (!morePower)
				continue;
			if (pu->queueUpgrade(upgrade))
			{
				upgraded = TRUE;
				if (TheGlobalData->m_aiTrace)
					printf("GX_POWER_UPGRADE %u %d %d %s %u %d\n", now, me, int(o->getID()), upgrade->getUpgradeName().str(), cash, surplus);
			}
		}
	}
}

// GeneralsX @feature ClaudeCode 22/12/2026 Janis: when the builders are all busy, the War Factories and Barracks are all
// training and money is still left, another builder pays, up to three: the next building need not wait.
void AIPlayer::addBusyBuilder()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_STEADY_ECONOMY) || !isMaverickAI() || m_wingRole == WingPocket ||
	    TheGameLogic->isInSinglePlayerGame() || TheGameLogic->isNoRushEconomyPhase() || dozerInQueue())
		return;
	Int builders = 0, busy = 0, factories = 0, training = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead())
			continue;
		if (o->isKindOf(KINDOF_DOZER) && o->getAI())
		{
			++builders;
			DozerAIInterface *dozer = o->getAI()->getDozerAIInterface();
			busy += !o->getAI()->isIdle() || (dozer && dozer->isAnyTaskPending());
		}
		else if ((o->isKindOf(KINDOF_FS_WARFACTORY) || o->isKindOf(KINDOF_FS_BARRACKS)) && !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
		         o->getProductionUpdateInterface())
		{
			++factories;
			training += o->getProductionUpdateInterface()->getProductionCount() > 0;
		}
	}
	if (!builders || builders >= 3 || busy < builders || !factories || training < factories)
		return;
	const ThingTemplate *dozer = nullptr;
	for (const ThingTemplate *t = TheThingFactory->firstTemplate(); t && !dozer; t = t->friend_getNextTemplate())
		if (t->isKindOf(KINDOF_DOZER) && m_player->canBuild(t) && findFactory(t, true) != nullptr)
			dozer = t;
	const UnsignedInt cash = m_player->getMoney()->countMoney();
	if (!dozer || cash < UnsignedInt(dozer->calcCostToBuild(m_player)) + 2000)
		return;
	queueDozer();
	if (TheGlobalData->m_aiTrace)
		printf("GX_BUSY_BUILDER %u %d %u %d %d\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), cash, builders, factories);
}


Bool AIPlayer::pocketHasSurplus() const
{
	return TheGameLogic->followsAIRules(AI_RULES_AIR_WING_SURPLUS) && m_wingRole == WingPocket &&
	    !TheGameLogic->isInSinglePlayerGame() && !TheGameLogic->isNoRushEconomyPhase() &&
	    m_player->getMoney()->countMoney() >= 20000;
}

void AIPlayer::doAdaptiveEconomy()
{
	if( m_player == nullptr || !m_player->isPlayableSide() )
		return;

	const Bool adaptive = TheGameLogic->usesTeamStrategy();
	const UnsignedInt cashOnHand = m_player->getMoney()->countMoney();
	const Bool excess = cashOnHand >= 6500;
	if( --m_expansionTimer > 0 )
	{
		// Keep production moving between the more expensive expansion checks.
		if (m_wingRole!=WingPocket && adaptive && isMaverickAI() && excess && !TheGameLogic->isNoRushEconomyPhase() &&
			m_expansionTimer % (2 * LOGICFRAMES_PER_SECOND) == 0)
			trainCounters(m_incomeHold);
		return;
	}
	m_expansionTimer = (adaptive && (excess || preparingArmy()) ? 6 : 15) * LOGICFRAMES_PER_SECOND;
	if (adaptive)
		m_strategy = preparingArmy() ? "Mobilizing" : (TheGameLogic->isNoRushEconomyPhase() ? "Growing income" :
			(isRushAI() && rushIsStalled(m_player) ? "Rebuilding" : "Expanding"));

	if( !m_influence.isBuilt() )
		rebuildInfluence();

	// GeneralsX @feature ClaudeCode 22/12/2026 Janis: the rush opening sells the Command Center, as human rushers do,
	// and like them the AI builds it again once a general's power it has bought is fired from there. Until a builder
	// can put it down, the units leave its price in the bank.
	UnsignedInt hqHold = 0;
	if (TheGameLogic->followsAIRules(AI_RULES_INCOME_WITH_ARMY) && isMaverickAI() && !TheGameLogic->isInSinglePlayerGame() &&
	    m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_COMMANDCENTER), KINDOFMASK_NONE) == 0)
	{
		Object *builder = nullptr;
		for (Object *o = TheGameLogic->getFirstObject(); o && !builder; o = o->getNextObject())
			if (o->getControllingPlayer() == m_player && !o->isEffectivelyDead() && o->isKindOf(KINDOF_DOZER) && !isForeign(o->getTemplate()))
				builder = o;
		const CommandSet *menu = builder ? TheControlBar->findCommandSet(builder->getCommandSetString()) : nullptr;
		const ThingTemplate *hq = nullptr;
		for (Int i = 0; menu && i < MAX_COMMANDS_PER_SET && !hq; ++i)
		{
			const CommandButton *button = menu->getCommandButton(i);
			const ThingTemplate *t = button && button->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT ? button->getThingTemplate() : nullptr;
			if (t && t->isKindOf(KINDOF_COMMANDCENTER) && m_player->canBuild(t))
				hq = t;
		}
		// A power we own the promotion for, in the Command Center's own menu.
		const CommandSet *powers = hq ? TheControlBar->findCommandSet(hq->friend_getCommandSetString()) : nullptr;
		const SpecialPowerTemplate *needed = nullptr;
		for (Int i = 0; powers && i < MAX_COMMANDS_PER_SET && !needed; ++i)
		{
			const CommandButton *button = powers->getCommandButton(i);
			const SpecialPowerTemplate *power = button ? button->getSpecialPowerTemplate() : nullptr;
			if (power && power->getRequiredScience() != SCIENCE_INVALID && m_player->hasScience(power->getRequiredScience()))
				needed = power;
		}
		const UnsignedInt frame = TheGameLogic->getFrame();
		const UnsignedInt hqCost = hq ? (UnsignedInt)hq->calcCostToBuild(m_player) : 0;
		const Bool settled = TheGameLogic->followsAIRules(AI_RULES_RUSH_SETTLES) && isRushAI() && hq && !needed &&
		    ((TheGameLogic->followsAIRules(AI_RULES_HQ_BEHIND_BASE) && frame >= 360u * LOGICFRAMES_PER_SECOND &&
		      cashOnHand >= hqCost + 3000) ||
		     ((frame >= 480u * LOGICFRAMES_PER_SECOND || (frame >= 240u * LOGICFRAMES_PER_SECOND && rushIsStalled(m_player))) &&
		      cashOnHand >= hqCost + 1500));
		Bool planned = FALSE;
		for (BuildListInfo *info = m_player->getBuildList(); (needed || settled) && info && !planned; info = info->getNext())
			planned = info->getTemplateName() == hq->getName() && info->getObjectID() == INVALID_ID && info->isBuildable() &&
			    info->isPriorityBuild();
		if ((needed || settled) && !planned)
		{
			const UnsignedInt cost = hq->calcCostToBuild(m_player);
			const Bool placed = cashOnHand >= cost && TheBuildAssistant->canMakeUnit(builder, hq) == CANMAKE_OK;
			if (placed)
				buildSpecificBuildingNearPosition(hq->getName(), &m_baseCenter);
			else
				hqHold = cost;
			if (TheGlobalData->m_aiTrace)
				printf("GX_HQ_FOR_POWER %u %d %s %s %u %d\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), hq->getName().str(),
				       needed ? needed->getName().str() : "settled", cashOnHand, int(placed));
		}
	}

	// GeneralsX @feature ClaudeCode 21/12/2026 Janis's Defcon 6 game: the Infantry General lost its only dozer at
	// 25:34 and spent the next twelve minutes' money on hackers and units, so it never built again. Without a
	// builder, and with a building that can make one, a new dozer comes before secondary income and counters.
	if (TheGameLogic->followsAIRules(AI_RULES_CAPTURE_BUILDER_HACKERS) && isMaverickAI() && !TheGameLogic->isInSinglePlayerGame() &&
	    m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_DOZER), KINDOFMASK_NONE) == 0)
	{
		const ThingTemplate *dozer = nullptr;
		for (const ThingTemplate *t = TheThingFactory->firstTemplate(); t && !dozer; t = t->friend_getNextTemplate())
			if (t->isKindOf(KINDOF_DOZER) && m_player->canBuild(t) && findFactory(t, true) != nullptr)
				dozer = t;
		if (dozer)
		{
			queueDozer();
			const Bool affordable = m_player->getMoney()->countMoney() >= UnsignedInt(dozer->calcCostToBuild(m_player));
			if (TheGlobalData->m_aiTrace)
				printf("GX_BUILDER_REPLACE %u %d %u %d %d\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(),
				       m_player->getMoney()->countMoney(), int(dozerInQueue()), int(affordable));
			// Short of its price, cheaper income such as hackers still comes first.
			if (affordable)
			{
				if (adaptive)
					m_strategy = "Replacing builder";
				return;
			}
		}
	}

	// GeneralsX @feature ClaudeCode 22/12/2026 Janis's Defcon 6 game: China held $25-40k for minutes after the
	// skirmish bonus money, with one builder that was always busy with defenses and supply centers. The extra
	// War Factories below never found a free builder and only one Barracks trained, so the money stayed idle
	// while the base lost its units. Money now buys builders first, then a second Barracks.
	if (TheGameLogic->followsAIRules(AI_RULES_RICH_PRODUCTION) && adaptive && isMaverickAI() && m_wingRole != WingPocket &&
	    !TheGameLogic->isInSinglePlayerGame() && !TheGameLogic->isNoRushEconomyPhase() && cashOnHand >= 8000)
	{
		const Int builders = m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_DOZER), KINDOFMASK_NONE);
		const Int wanted = cashOnHand >= 20000 ? 3 : 2;
		if (builders > 0 && builders < wanted && !dozerInQueue())
		{
			queueDozer();
			if (TheGlobalData->m_aiTrace)
				printf("GX_RICH_BUILDER %u %d %u %d\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), cashOnHand, builders);
		}
		if (cashOnHand >= 15000)
			queueRushStructure(KINDOF_FS_BARRACKS, 2);
	}

	// GeneralsX @feature ClaudeCode 22/12/2026 A destroyed Barracks or War Factory comes back once the build list
	// has no rebuilds left for it, as a human would put it down again.
	if (TheGameLogic->followsAIRules(AI_RULES_REBUILD_PRODUCTION) && adaptive && (isMaverickAI() || isRushAI()) &&
	    m_wingRole != WingPocket && !TheGameLogic->isInSinglePlayerGame() && !TheGameLogic->isNoRushEconomyPhase() &&
	    TheGameLogic->getFrame() >= 180u * LOGICFRAMES_PER_SECOND && cashOnHand >= 3000)
	{
		if (m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_FS_BARRACKS), KINDOFMASK_NONE) == 0)
			queueRushStructure(KINDOF_FS_BARRACKS, 1);
		else if (cashOnHand >= 5000 && m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_FS_WARFACTORY), KINDOFMASK_NONE) == 0)
			queueRushStructure(KINDOF_FS_WARFACTORY, 1);
	}
	// Hackers are income that needs no supply pile: China builds their Internet Center once the game settles.
	if (TheGameLogic->followsAIRules(AI_RULES_RUSH_SETTLES) && adaptive && isMaverickAI() && m_player->getSide().startsWith("China") &&
	    m_wingRole != WingPocket && !TheGameLogic->isInSinglePlayerGame() && !TheGameLogic->isNoRushEconomyPhase() &&
	    TheGameLogic->getFrame() >= 600u * LOGICFRAMES_PER_SECOND && cashOnHand >= 4000 &&
	    m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_FS_INTERNET_CENTER), KINDOFMASK_NONE) == 0)
		queueRushStructure(KINDOF_FS_INTERNET_CENTER, 1);

	if( !TheGameLogic->isInSinglePlayerGame() && !isSavingForSupplyCenter() && isOutOfSupplies() )
		queueNextSupplyCenter();
	if( isSavingForSupplyCenter() )
		return;

	// GeneralsX @feature ClaudeCode 22/12/2026 Janis: income and army both. Saving for income no longer stops the
	// units; they only leave its price, and that of a missing power plant, in the bank.
	const Bool withArmy = TheGameLogic->followsAIRules(AI_RULES_INCOME_WITH_ARMY) && isMaverickAI();
	Int hold = 0;
	if (investInSecondaryIncome(withArmy ? &hold : nullptr))
	{
		if (adaptive)
			m_strategy = "Saving for income";
		if (!withArmy)
			return;
		m_incomeHold = hold + powerPlantHold() + hqHold;
		if (m_wingRole != WingPocket && adaptive)
			trainCounters(m_incomeHold);
		return;
	}
	if (withArmy)
		m_incomeHold = powerPlantHold() + hqHold;
	addBusyBuilder();
	if (pocketHasSurplus())
	{
		m_strategy = "Spending surplus";
		queueRushStructure(KINDOF_FS_WARFACTORY, cashOnHand >= 50000 ? 2 : 1);
		if (cashOnHand >= 40000)
			queueRushStructure(KINDOF_FS_SUPERWEAPON, 2);
		trainCounters(max(m_incomeHold, 10000));
		return;
	}
	if (m_wingRole==WingPocket) return;
	if (adaptive && (isMaverickAI() || preparingArmy()))
	{
		trainCounters(m_incomeHold);
		if (excess && !TheGameLogic->isNoRushEconomyPhase())
		{
			if (m_player->getMoney()->countMoney() >= 10000)
				queueRushStructure(KINDOF_FS_WARFACTORY, cashOnHand >= 15000 ? 3 : 2);
			trainCounters(m_incomeHold);
		}
	}
	if (TheGameLogic->isNoRushEconomyPhase())
		return;

	// GeneralsX @feature fbraz3 01/12/2026 Actively build China Speaker/Propaganda Towers near production/choke hubs
	if( m_baseCenterSet && m_player->getMoney()->countMoney() >= 800 )
	{
		const ThingTemplate *speakerTmpl = nullptr;
		for( const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate() )
		{
			if( !t->isKindOf( KINDOF_STRUCTURE ) || !m_player->canBuild( t ) )
				continue;
			if( maverickTemplateHasPropagandaBehavior( t ) )
			{
				speakerTmpl = t;
				break;
			}
		}

		if( speakerTmpl != nullptr )
		{
			Int speakerCount = 0;
			for( BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext() )
			{
				if( info->getTemplateName() == speakerTmpl->getName() )
				{
					Object *existing = TheGameLogic->findObjectByID( info->getObjectID() );
					if( existing != nullptr || (info->getObjectID() == INVALID_ID && info->isBuildable()) )
						++speakerCount;
				}
			}

			const Int targetSpeakers = (m_player->getMoney()->countMoney() >= 1600) ? 2 : 1;
			if( speakerCount < targetSpeakers )
			{
				Coord3D anchor = m_baseCenter;
				for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
				{
					if( obj->isEffectivelyDead() || obj->getControllingPlayer() != m_player )
						continue;
					if( obj->isKindOf( KINDOF_FS_WARFACTORY ) && !obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
					{
						anchor = *obj->getPosition();
						break;
					}
				}

				const Real angle = speakerTmpl->getPlacementViewAngle();
				static const Real offsets[4][2] = { { 130.0f, 0.0f }, { -130.0f, 0.0f }, { 0.0f, 130.0f }, { 0.0f, -130.0f } };
				Coord3D buildPos = anchor;
				Bool foundLegal = FALSE;
				for( Int ring = 0; ring < 2 && !foundLegal; ++ring )
				{
					const Real scale = (ring == 0) ? 1.0f : 1.6f;
					for( Int dir = 0; dir < 4; ++dir )
					{
						Coord3D candidate = anchor;
						candidate.x += offsets[dir][0] * scale;
						candidate.y += offsets[dir][1] * scale;
						candidate.z = TheTerrainLogic->getGroundHeight( candidate.x, candidate.y );
						if( TheBuildAssistant->isLocationLegalToBuild( &candidate, speakerTmpl, angle,
								BuildAssistant::CLEAR_PATH | BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP,
								nullptr, m_player ) == LBC_OK )
						{
							buildPos = candidate;
							foundLegal = TRUE;
							break;
						}
					}
				}
				TheTerrainVisual->removeAllBibs();
				if( foundLegal )
				{
					buildPos.z = 0;
					m_player->addToPriorityBuildList( speakerTmpl->getName(), &buildPos, angle );
				}
			}
		}
	}

	// GeneralsX @feature fbraz3 01/12/2026 Rebuild destroyed Command Center anywhere safe, or build a 2nd CC when wealthy
	Bool savingForCC = FALSE;
	{
		const ThingTemplate *ccTmpl = nullptr;
		for( const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate() )
		{
			if( t->isKindOf( KINDOF_STRUCTURE ) && t->isKindOf( KINDOF_COMMANDCENTER ) && m_player->canBuild( t ) )
			{
				ccTmpl = t;
				break;
			}
		}

		if( ccTmpl != nullptr )
		{
			Int ccCount = 0;
			Int myCombatGround = 0;
			Coord3D firstCCPos = m_baseCenter;
			Coord3D safeHubPos = m_baseCenter;
			Int safeHubPriority = 0;
			Bool hasOldBaseStructure = FALSE;

			for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
			{
				if( obj->isEffectivelyDead() || obj->getControllingPlayer() != m_player )
					continue;
				if( obj->isKindOf( KINDOF_COMMANDCENTER ) && !obj->testStatus( OBJECT_STATUS_SOLD ) )
				{
					if( ccCount == 0 )
						firstCCPos = *obj->getPosition();
					++ccCount;
				}
				if( obj->isKindOf( KINDOF_VEHICLE ) && obj->isKindOf( KINDOF_CAN_ATTACK ) &&
					!obj->isKindOf( KINDOF_AIRCRAFT ) && !obj->isKindOf( KINDOF_DOZER ) && !obj->isKindOf( KINDOF_HARVESTER ) )
				{
					++myCombatGround;
				}
				if( obj->isKindOf( KINDOF_STRUCTURE ) && !obj->testStatus( OBJECT_STATUS_SOLD ) )
				{
					if( sqr( obj->getPosition()->x - m_baseCenter.x ) + sqr( obj->getPosition()->y - m_baseCenter.y ) <= sqr( m_baseRadius ) )
						hasOldBaseStructure = TRUE;
					if( maverickIsSafeHub( obj, m_influence ) )
					{
						Int prio = 1;
						if( obj->isKindOf( KINDOF_CASH_GENERATOR ) )
							prio = 2;
						if( obj->isKindOf( KINDOF_FS_WARFACTORY ) )
							prio = 3;
						if( prio > safeHubPriority )
						{
							safeHubPriority = prio;
							safeHubPos = *obj->getPosition();
						}
					}
				}
			}

			for( BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext() )
			{
				if( info->getTemplateName() == ccTmpl->getName() && info->getObjectID() == INVALID_ID && info->isBuildable() )
					++ccCount;
			}

			const UnsignedInt cash = m_player->getMoney()->countMoney();
			const Bool needRebuildCC = (ccCount == 0);
			const Bool wantSecondCC = (ccCount == 1 && cash >= 6000 && myCombatGround >= 6);
			if( needRebuildCC && cash < (UnsignedInt)ccTmpl->calcCostToBuild( m_player ) + 500 )
				savingForCC = TRUE;

			Object *dozer = (needRebuildCC || wantSecondCC) ? findDozer( &m_baseCenter ) : nullptr;
			if( (needRebuildCC || wantSecondCC) && dozer != nullptr && TheBuildAssistant->canMakeUnit( dozer, ccTmpl ) == CANMAKE_OK )
			{
				Coord3D anchor = m_baseCenter;
				if( needRebuildCC )
				{
					if( safeHubPriority > 0 )
						anchor = safeHubPos;
					else if( maverickIsSafeHub( dozer, m_influence ) )
						anchor = *dozer->getPosition();
				}
				else
				{
					for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
					{
						if( obj->isEffectivelyDead() || obj->getControllingPlayer() != m_player )
							continue;
						if( obj->isKindOf( KINDOF_CASH_GENERATOR ) && maverickIsSafeHub( obj, m_influence ) )
						{
							if( sqr( obj->getPosition()->x - firstCCPos.x ) + sqr( obj->getPosition()->y - firstCCPos.y ) >= sqr( 350.0f ) )
							{
								anchor = *obj->getPosition();
								break;
							}
						}
					}
				}

				static const Real kDirs[8][2] = {
					{  1.0f,  0.0f }, { -1.0f,  0.0f }, {  0.0f,  1.0f }, {  0.0f, -1.0f },
					{  0.70710678f,  0.70710678f }, { -0.70710678f,  0.70710678f },
					{  0.70710678f, -0.70710678f }, { -0.70710678f, -0.70710678f }
				};
				static const Real kRebuildRings[4] = { 0.0f, 180.0f, 320.0f, 480.0f };
				static const Real kSecondRings[3] = { 260.0f, 400.0f, 540.0f };
				const Real *rings = needRebuildCC ? kRebuildRings : kSecondRings;
				const Int numRings = needRebuildCC ? 4 : 3;
				const Real angle = ccTmpl->getPlacementViewAngle();
				Coord3D buildPos = anchor;
				Bool foundLegal = FALSE;

				for( Int r = 0; r < numRings && !foundLegal; ++r )
				{
					const Int dirCount = (rings[r] <= 1.0f) ? 1 : 8;
					for( Int d = 0; d < dirCount; ++d )
					{
						Coord3D cand = anchor;
						cand.x += kDirs[d][0] * rings[r];
						cand.y += kDirs[d][1] * rings[r];
						cand.z = TheTerrainLogic->getGroundHeight( cand.x, cand.y );
						if( wantSecondCC && (sqr( cand.x - firstCCPos.x ) + sqr( cand.y - firstCCPos.y ) < sqr( 350.0f )) )
							continue;
						if( m_influence.enemyAt( cand.x, cand.y ) > m_influence.friendAt( cand.x, cand.y ) )
							continue;
						if( !isLocationSafe( &cand, ccTmpl ) )
							continue;
						if( TheBuildAssistant->isLocationLegalToBuild( &cand, ccTmpl, angle,
								BuildAssistant::CLEAR_PATH | BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP,
								nullptr, m_player ) == LBC_OK )
						{
							buildPos = cand;
							foundLegal = TRUE;
							break;
						}
					}
				}
				TheTerrainVisual->removeAllBibs();
				if( foundLegal )
				{
					buildPos.z = 0;
					m_player->addToPriorityBuildList( ccTmpl->getName(), &buildPos, angle );
					if( needRebuildCC )
					{
						m_readyToBuildStructure = true;
						m_buildDelay = 0;
						if( !hasOldBaseStructure )
						{
							m_baseCenter = buildPos;
							m_baseCenterSet = TRUE;
						}
					}
				}
			}
		}
	}
	if( savingForCC )
		return;

	// GeneralsX @feature fbraz3 01/12/2026 Fortify unprotected Supply Centers / expansions with Tunnel Network or Base Defense
	const Bool defendEntry = TheGameLogic->usesWingSupport() && m_wingRole == WingFlank;
	Coord3D entry = m_baseCenter;
	if (defendEntry)
	{
		// The inner approach runs diagonally from the centre toward this flank.
		entry.x += (1750.0f - entry.x) * 0.36f;
		entry.y += (1750.0f - entry.y) * 0.36f;
	}
	if( m_baseCenterSet && !(TheGameLogic->usesWingSupport() && isWingPocket()) && m_player->getMoney()->countMoney() >= 1100 )
	{
		Object *unprotectedSupply = nullptr;
		for( Object *sup = TheGameLogic->getFirstObject(); sup; sup = sup->getNextObject() )
		{
			if( sup->isEffectivelyDead() || sup->getControllingPlayer() != m_player )
				continue;
			if( !sup->isKindOf( KINDOF_CASH_GENERATOR ) || sup->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || sup->testStatus( OBJECT_STATUS_SOLD ) )
				continue;
			// GeneralsX @bugfix ClaudeCode 20/12/2026 Janis: inside the main base the defenses at its entrance cover the
			// supply; a gun beside each Supply Center there is money not spent at the entrance.
			if( !defendEntry && TheGameLogic->followsAIRules( AI_RULES_FIELD_FIXES ) &&
			    sqr( sup->getPosition()->x - m_baseCenter.x ) + sqr( sup->getPosition()->y - m_baseCenter.y ) < sqr( m_baseRadius * 1.5f ) )
				continue;

			Bool hasDefense = FALSE;
			const Coord3D *sPos = defendEntry ? &entry : sup->getPosition();
			for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
			{
				if( obj->isEffectivelyDead() || obj->getControllingPlayer() != m_player || !obj->isKindOf( KINDOF_STRUCTURE ) || obj->testStatus( OBJECT_STATUS_SOLD ) )
					continue;
				if( !obj->isKindOf( KINDOF_FS_BASE_DEFENSE ) && !(obj->getContain() != nullptr && obj->getContain()->isTunnelContain()) )
					continue;
				if( sqr( obj->getPosition()->x - sPos->x ) + sqr( obj->getPosition()->y - sPos->y ) <= sqr( 380.0f ) )
				{
					hasDefense = TRUE;
					break;
				}
			}
			if( !hasDefense )
			{
				for( BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext() )
				{
					if( info->getObjectID() != INVALID_ID || !info->isBuildable() )
						continue;
					const ThingTemplate *bt = TheThingFactory->findTemplate( info->getTemplateName() );
					if( bt == nullptr )
						continue;
					if( !bt->isKindOf( KINDOF_FS_BASE_DEFENSE ) && !maverickTemplateHasModule( bt, "TunnelContain" ) )
						continue;
					if( sqr( info->getLocation()->x - sPos->x ) + sqr( info->getLocation()->y - sPos->y ) <= sqr( 380.0f ) )
					{
						hasDefense = TRUE;
						break;
					}
				}
			}
			if( !hasDefense )
			{
				unprotectedSupply = sup;
				break;
			}
		}

		if( unprotectedSupply != nullptr )
		{
			const ThingTemplate *defTmpl = nullptr;
			// Use scouted aircraft or a disclosed Air Force general when choosing defenses.
			Bool expectsAircraft = TheGameLogic->isNoRushActive() && rushHasKnownOpponent("AmericaAirForceGeneral");
			Int knownArmor = 0;
			Int knownInfantry = 0;
			if (TheGameLogic->isNoRushActive())
			{
				for (const Object *enemy = TheGameLogic->getFirstObject(); enemy; enemy = enemy->getNextObject())
				{
					if (enemy->isEffectivelyDead() || !enemy->isKindOf(KINDOF_CAN_ATTACK) ||
						m_player->getRelationship(enemy->getTeam()) != ENEMIES ||
						!maverickKnowsAbout(enemy, m_player->getPlayerIndex()))
						continue;
					if (enemy->isKindOf(KINDOF_AIRCRAFT))
						expectsAircraft = TRUE;
					else if (enemy->isKindOf(KINDOF_VEHICLE))
						++knownArmor;
					else if (enemy->isKindOf(KINDOF_INFANTRY))
						++knownInfantry;
				}
			}
			Int defPrio = 0;
			for( const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate() )
			{
				if( !t->isKindOf( KINDOF_STRUCTURE ) || !m_player->canBuild( t ) )
					continue;
				if( t->isKindOf( KINDOF_FS_SUPERWEAPON ) || t->isKindOf( KINDOF_COMMANDCENTER ) )
					continue;
				if (deferBaseDefense(t))
					continue;
				Int prio = 0;
				if( maverickTemplateHasModule( t, "TunnelContain" ) )
					prio = 3;
				else if( t->isKindOf( KINDOF_FS_BASE_DEFENSE ) && t->isKindOf( KINDOF_CAN_ATTACK ) )
					prio = (maverickTemplateCanAttackAir( t ) || maverickTemplateHasContain( t )) ? 2 : 1;
				if (prio > 0)
				{
					if (expectsAircraft && maverickTemplateCanAttackAir(t))
						prio += 3;
					if (knownArmor > knownInfantry && maverickTemplatePreferredAgainst(t, KINDOF_VEHICLE))
						prio += 2;
					if (knownInfantry > knownArmor && maverickTemplatePreferredAgainst(t, KINDOF_INFANTRY))
						prio += 2;
				}
				if( prio > defPrio )
				{
					defPrio = prio;
					defTmpl = t;
				}
			}

			const Coord3D *anchor = defendEntry ? &entry : unprotectedSupply->getPosition();
			Object *dozer = findDozer(anchor);
			if( defTmpl != nullptr && dozer != nullptr && TheBuildAssistant->canMakeUnit( dozer, defTmpl ) == CANMAKE_OK )
			{
				static const Real kDirs[8][2] = {
					{  1.0f,  0.0f }, { -1.0f,  0.0f }, {  0.0f,  1.0f }, {  0.0f, -1.0f },
					{  0.70710678f,  0.70710678f }, { -0.70710678f,  0.70710678f },
					{  0.70710678f, -0.70710678f }, { -0.70710678f, -0.70710678f }
				};
				static const Real kRings[2] = { 150.0f, 230.0f };
				const Real angle = defTmpl->getPlacementViewAngle();
				Coord3D buildPos = *anchor;
				Bool foundLegal = FALSE;
				for( Int r = 0; r < 2 && !foundLegal; ++r )
				{
					for( Int d = 0; d < 8; ++d )
					{
						Coord3D cand = *anchor;
						cand.x += kDirs[d][0] * kRings[r];
						cand.y += kDirs[d][1] * kRings[r];
						if (!wingDefenseSite(cand))
							continue;
						cand.z = TheTerrainLogic->getGroundHeight( cand.x, cand.y );
						if( m_influence.enemyAt( cand.x, cand.y ) > m_influence.friendAt( cand.x, cand.y ) )
							continue;
						if( !isLocationSafe( &cand, defTmpl ) )
							continue;
						if( TheBuildAssistant->isLocationLegalToBuild( &cand, defTmpl, angle,
								BuildAssistant::CLEAR_PATH | BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP,
								nullptr, m_player ) == LBC_OK )
						{
							buildPos = cand;
							foundLegal = TRUE;
							break;
						}
					}
				}
				TheTerrainVisual->removeAllBibs();
				if( foundLegal )
				{
					buildPos.z = 0;
					m_player->addToPriorityBuildList( defTmpl->getName(), &buildPos, angle );
				}
			}
		}
	}

	// GeneralsX @feature fbraz3 02/12/2026 Build forward War Factory / Arms Dealer at safe distant expansions when wealthy
	if( m_baseCenterSet && m_player->getMoney()->countMoney() >= 3500 )
	{
		Object *forwardSupply = nullptr;
		for( Object *sup = TheGameLogic->getFirstObject(); sup; sup = sup->getNextObject() )
		{
			if( sup->isEffectivelyDead() || sup->getControllingPlayer() != m_player )
				continue;
			if( !sup->isKindOf( KINDOF_CASH_GENERATOR ) || sup->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || sup->testStatus( OBJECT_STATUS_SOLD ) )
				continue;
			if( !maverickIsSafeHub( sup, m_influence ) )
				continue;
			const Coord3D *sPos = sup->getPosition();
			if( sqr( sPos->x - m_baseCenter.x ) + sqr( sPos->y - m_baseCenter.y ) <= sqr( m_baseRadius * 1.8f ) )
				continue;

			Bool hasWarFactory = FALSE;
			for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
			{
				if( obj->isEffectivelyDead() || obj->getControllingPlayer() != m_player || !obj->isKindOf( KINDOF_FS_WARFACTORY ) || obj->testStatus( OBJECT_STATUS_SOLD ) )
					continue;
				if( sqr( obj->getPosition()->x - sPos->x ) + sqr( obj->getPosition()->y - sPos->y ) <= sqr( 650.0f ) )
				{
					hasWarFactory = TRUE;
					break;
				}
			}
			if( !hasWarFactory )
			{
				for( BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext() )
				{
					if( info->getObjectID() != INVALID_ID || !info->isBuildable() )
						continue;
					const ThingTemplate *bt = TheThingFactory->findTemplate( info->getTemplateName() );
					if( bt && bt->isKindOf( KINDOF_FS_WARFACTORY ) &&
						sqr( info->getLocation()->x - sPos->x ) + sqr( info->getLocation()->y - sPos->y ) <= sqr( 650.0f ) )
					{
						hasWarFactory = TRUE;
						break;
					}
				}
			}
			if( !hasWarFactory )
			{
				forwardSupply = sup;
				break;
			}
		}

		if( forwardSupply != nullptr )
		{
			const ThingTemplate *wfTmpl = nullptr;
			for( const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate() )
			{
				if( t->isKindOf( KINDOF_STRUCTURE ) && t->isKindOf( KINDOF_FS_WARFACTORY ) && m_player->canBuild( t ) )
				{
					wfTmpl = t;
					break;
				}
			}
			Object *dozer = findDozer( forwardSupply->getPosition() );
			if( wfTmpl != nullptr && dozer != nullptr && TheBuildAssistant->canMakeUnit( dozer, wfTmpl ) == CANMAKE_OK )
			{
				static const Real kDirs[8][2] = {
					{  1.0f,  0.0f }, { -1.0f,  0.0f }, {  0.0f,  1.0f }, {  0.0f, -1.0f },
					{  0.70710678f,  0.70710678f }, { -0.70710678f,  0.70710678f },
					{  0.70710678f, -0.70710678f }, { -0.70710678f, -0.70710678f }
				};
				static const Real kRings[2] = { 200.0f, 320.0f };
				const Real angle = wfTmpl->getPlacementViewAngle();
				const Coord3D *anchor = forwardSupply->getPosition();
				Coord3D buildPos = *anchor;
				Bool foundLegal = FALSE;
				for( Int r = 0; r < 2 && !foundLegal; ++r )
				{
					for( Int d = 0; d < 8; ++d )
					{
						Coord3D cand = *anchor;
						cand.x += kDirs[d][0] * kRings[r];
						cand.y += kDirs[d][1] * kRings[r];
						cand.z = TheTerrainLogic->getGroundHeight( cand.x, cand.y );
						if( m_influence.enemyAt( cand.x, cand.y ) > m_influence.friendAt( cand.x, cand.y ) )
							continue;
						if( !isLocationSafe( &cand, wfTmpl ) )
							continue;
						if( TheBuildAssistant->isLocationLegalToBuild( &cand, wfTmpl, angle,
								BuildAssistant::CLEAR_PATH | BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP,
								nullptr, m_player ) == LBC_OK )
						{
							buildPos = cand;
							foundLegal = TRUE;
							break;
						}
					}
				}
				TheTerrainVisual->removeAllBibs();
				if( foundLegal )
				{
					buildPos.z = 0;
					m_player->addToPriorityBuildList( wfTmpl->getName(), &buildPos, angle );
				}
			}
		}
	}

	// GeneralsX @feature fbraz3 01/12/2026 Inject missing support/siege units (healer / detector / siege / transport passengers) and pro faction upgrades
	if( m_player->getMoney()->countMoney() >= 900 && !scoutInQueue() )
	{
		Int myCombatGround = 0, myHealers = 0, myDetectors = 0, myLongRangeSiege = 0, enemyStealth = 0;
		Int myUnderfilledTransports = 0, myFreeInfantry = 0;
		const Int me = m_player->getPlayerIndex();
		static const NameKeyType key_StealthDetectorUpdate = NAMEKEY( "StealthDetectorUpdate" );
		for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
		{
			if( obj->isEffectivelyDead() )
				continue;
			if( obj->getControllingPlayer() == m_player )
			{
				if( maverickIsMobileHealer( obj ) )
					++myHealers;
				if( !obj->isKindOf( KINDOF_STRUCTURE ) && obj->findUpdateModule( key_StealthDetectorUpdate ) != nullptr )
					++myDetectors;
				if( obj->isKindOf( KINDOF_VEHICLE ) && obj->isKindOf( KINDOF_CAN_ATTACK ) && !obj->isKindOf( KINDOF_AIRCRAFT ) && !obj->isKindOf( KINDOF_DOZER ) && !obj->isKindOf( KINDOF_HARVESTER ) )
					++myCombatGround;
				if( !obj->isKindOf( KINDOF_STRUCTURE ) && !obj->isKindOf( KINDOF_AIRCRAFT ) && maverickTemplateMaxWeaponRange( obj->getTemplate() ) >= 300.0f )
					++myLongRangeSiege;
				const ContainModuleInterface *contain = obj->getContain();
				if( !obj->isKindOf( KINDOF_STRUCTURE ) && !obj->isKindOf( KINDOF_AIRCRAFT ) && contain != nullptr && contain->isPassengerAllowedToFire() &&
					contain->getContainMax() > 0 && contain->getContainCount() < (UnsignedInt)contain->getContainMax() )
					++myUnderfilledTransports;
				if( !obj->isContained() && obj->isKindOf( KINDOF_INFANTRY ) && obj->isKindOf( KINDOF_CAN_ATTACK ) && !obj->isKindOf( KINDOF_DOZER ) )
					++myFreeInfantry;
			}
			else if( m_player->getRelationship( obj->getTeam() ) == ENEMIES && maverickKnowsAbout( obj, me ) )
			{
				if( obj->testStatus( OBJECT_STATUS_STEALTHED ) || obj->isKindOf( KINDOF_STEALTH_GARRISON ) )
					++enemyStealth;
			}
		}

		const ThingTemplate *supportTmpl = nullptr;
		if( myUnderfilledTransports > 0 && myFreeInfantry < 2 )
		{
			const ThingTemplate *fallbackInf = nullptr;
			for( const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate() )
			{
				if( !t->isKindOf( KINDOF_INFANTRY ) || !t->isKindOf( KINDOF_CAN_ATTACK ) || t->isKindOf( KINDOF_DOZER ) || !m_player->canBuild( t ) )
					continue;
				if( findMaverickUnitFactory( t ) == nullptr )
					continue;
				if( maverickTemplatePreferredAgainst( t, KINDOF_VEHICLE ) )
				{
					supportTmpl = t;
					break;
				}
				if( fallbackInf == nullptr )
					fallbackInf = t;
			}
			if( supportTmpl == nullptr )
				supportTmpl = fallbackInf;
		}
		if( supportTmpl == nullptr && m_player->getMoney()->countMoney() >= 1400 && myCombatGround >= 2 && myHealers == 0 )
		{
			for( const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate() )
			{
				if( !t->isKindOf( KINDOF_VEHICLE ) || t->isKindOf( KINDOF_CAN_ATTACK ) || t->isKindOf( KINDOF_STRUCTURE ) || !m_player->canBuild( t ) )
					continue;
				if( maverickTemplateHasModule( t, "AutoHealBehavior" ) && findMaverickUnitFactory( t ) != nullptr )
				{
					supportTmpl = t;
					break;
				}
			}
		}
		if( supportTmpl == nullptr && m_player->getMoney()->countMoney() >= 1400 && enemyStealth > 0 && myDetectors == 0 )
		{
			for( const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate() )
			{
				if( t->isKindOf( KINDOF_STRUCTURE ) || t->isKindOf( KINDOF_AIRCRAFT ) || !m_player->canBuild( t ) )
					continue;
				if( maverickTemplateHasModule( t, "StealthDetectorUpdate" ) && findMaverickUnitFactory( t ) != nullptr )
				{
					supportTmpl = t;
					break;
				}
			}
		}
		if( supportTmpl == nullptr && m_player->getMoney()->countMoney() >= 1400 && myCombatGround >= 4 && myLongRangeSiege < 2 )
		{
			for( const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate() )
			{
				if( !t->isKindOf( KINDOF_VEHICLE ) || !t->isKindOf( KINDOF_CAN_ATTACK ) || t->isKindOf( KINDOF_AIRCRAFT ) || !m_player->canBuild( t ) )
					continue;
				if( maverickTemplateMaxWeaponRange( t ) >= 300.0f && findMaverickUnitFactory( t ) != nullptr )
				{
					supportTmpl = t;
					break;
				}
			}
		}
		if( supportTmpl != nullptr )
		{
			Bool canBuildUnits = m_player->getCanBuildUnits();
			m_player->setCanBuildUnits( true );
			queueMaverickDefaultTeamUnit( supportTmpl );
			m_player->setCanBuildUnits( canBuildUnits );
		}
	}

	if( TheUpgradeCenter != nullptr && m_player->getMoney()->countMoney() >= 1000 )
	{
		static const char *const kProUpgrades[] = {
			"Upgrade_AmericaSupplyLines",
			"Upgrade_GLAWorkerShoes",
			"Upgrade_ChinaSubliminalMessaging",
			"Upgrade_GLAFortifiedStructure",
			"Upgrade_AmericaTOWMissile",
			"Upgrade_AmericaCountermeasures",
			"Upgrade_AmericaStealthComanche",
			"Upgrade_AirForceLaserMissiles",
			"Upgrade_GLABuggyAmmo",
			"Upgrade_GLAAPBullets",
			"Upgrade_GLAScorpionRocket",
			"Upgrade_GLAAnthraxGamma",
			"Upgrade_GLADemolitions",
			"Upgrade_ChinaBlackNapalm",
			"Upgrade_AmericaAdvancedTraining",
			"Upgrade_ChinaChainGuns",
			"Upgrade_ChinaUraniumShells",
			"Upgrade_ChinaNuclearTanks",
		};
		const UnsignedInt cash = m_player->getMoney()->countMoney();
		for( size_t i = 0; i < sizeof(kProUpgrades) / sizeof(kProUpgrades[0]); ++i )
		{
			// GeneralsX @bugfix ClaudeCode 20/12/2026 Janis: the Raptors' Laser Guided Missiles were listed under a name the
			// game does not have, so the Air Force never bought them.
			const Bool laserMissiles = strcmp( kProUpgrades[i], "Upgrade_AirForceLaserMissiles" ) == 0 &&
				TheGameLogic->followsAIRules( AI_RULES_RAPTOR_STRIKES );
			// GeneralsX @bugfix Codex 20/12/2026 Validate upgrade identifiers against the retail INI data.
			const char *name = laserMissiles ? "Upgrade_AmericaLaserMissiles" : kProUpgrades[i];
			if (TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES))
			{
				if (strcmp(name, "Upgrade_AmericaStealthComanche") == 0)
					name = "AirF_Upgrade_StealthComanche";
				else if (strcmp(name, "Upgrade_GLAAnthraxGamma") == 0)
					name = "Chem_Upgrade_GLAAnthraxGamma";
				else if (strcmp(name, "Upgrade_GLADemolitions") == 0)
					name = "Demo_Upgrade_SuicideBomb";
			}
			const AsciiString upgName(name);
			const UpgradeTemplate *upg = TheUpgradeCenter->findUpgrade( upgName );
			if( upg == nullptr || upg->getUpgradeType() == UPGRADE_TYPE_OBJECT )
				continue;
			if( m_player->hasUpgradeComplete( upg ) || m_player->hasUpgradeInProduction( upg ) )
				continue;
			if( strcmp( kProUpgrades[i], "Upgrade_ChinaChainGuns" ) == 0 && cash < 2000 )
				continue;
			if( TheUpgradeCenter->canAffordUpgrade( m_player, upg ) && buildUpgrade( upgName ) )
			{
				break;
			}
		}
	}

	if( m_player->getMoney()->countMoney() >= 1500 )
		queueNextSupplyCenter();
}
