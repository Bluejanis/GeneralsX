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

// AIPlayerRush.cpp ////////////////////////////////////////////////////////////////////////////
// Rush openings, transport kiting and counter production.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"
#include "Common/Recorder.h"

using namespace MaverickAI;


// GeneralsX @feature Codex 16/12/2026 Select rush plans using the public lobby faction or observed enemy buildings.
Bool AIPlayer::rushHasKnownOpponent(const char *faction)
{
	Player *enemy = getAiEnemy();
	if (!enemy || !enemy->getSide().startsWith(faction))
		return FALSE;

	if (TheGameInfo)
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const GameSlot *slot = TheGameInfo->getConstSlot(i);
			if (slot && slot->isOccupied() && slot->getStartPos() == enemy->getMpStartIndex() &&
				slot->hasSavedOriginalSetup() && slot->getOriginalPlayerTemplate() >= 0)
				return TRUE;
		}
	}

	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() == enemy && !obj->isEffectivelyDead() &&
			obj->isKindOf(KINDOF_STRUCTURE) && maverickKnowsAbout(obj, m_player->getPlayerIndex()))
			return TRUE;
	}
	return FALSE;
}

Int AIPlayer::rushWarFactoryLimit()
{
	if (nuclearTankRush())
		return m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_FS_SUPPLY_CENTER), KINDOFMASK_NONE) >= 2 ? 2 : 1;
	return m_player->getSide().startsWith("China") && rushHasKnownOpponent("China") &&
		m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_FS_SUPPLY_CENTER), KINDOFMASK_NONE) >= 2 ? 2 : 1;
}

void AIPlayer::queueRushStructure(KindOfType kind, Int goal)
{
	const Int owned = m_player->countObjects(MAKE_KINDOF_MASK(kind), KINDOFMASK_NONE);
	if (owned >= goal)
		return;
	for (BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext())
	{
		const ThingTemplate *planned = TheThingFactory->findTemplate(info->getTemplateName());
		if (planned && planned->isKindOf(kind) && info->isPriorityBuild() &&
			info->isBuildable() && info->getObjectID() == INVALID_ID)
		{
			return;
		}
	}

	Object *builder = findDozer(&m_baseCenter);
	if (!builder)
		return;
	const CommandSet *set = TheControlBar->findCommandSet(builder->getCommandSetString());
	for (Int i = 0; set && i < MAX_COMMANDS_PER_SET; ++i)
	{
		const CommandButton *button = set->getCommandButton(i);
		const ThingTemplate *structure = button ? button->getThingTemplate() : nullptr;
		if (structure && structure->isKindOf(kind) && button->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT &&
			TheBuildAssistant->canMakeUnit(builder, structure) == CANMAKE_OK)
		{
			buildSpecificBuildingNearPosition(structure->getName(), &m_baseCenter);
			m_buildDelay = 0;
			return;
		}
	}
}

// GeneralsX @feature ClaudeCode 23/12/2026 Janis: an air raid opening builds what the raid needs first: the Helix's
// Airfield, or the War Factory the Combat Chinook needs, with one Barracks for the riders. The build list's other
// buildings wait until that is going up; Supply Centers and power do not.
Bool AIPlayer::airRaidHoldsBuilding(const ThingTemplate *plan) const
{
	if (!m_airRaidOpening || !plan || !TheGameLogic->followsAIRules(AI_RULES_GUNSHIP_RUSH) || !isRushAI() ||
	    TheGameLogic->getFrame() >= 240u * LOGICFRAMES_PER_SECOND || plan->isKindOf(KINDOF_FS_SUPPLY_CENTER) ||
	    plan->isKindOf(KINDOF_FS_POWER) || plan->isKindOf(KINDOF_COMMANDCENTER))
		return FALSE;
	const KindOfType needed = m_airRaidOpening == 1 ? KINDOF_FS_AIRFIELD : KINDOF_FS_WARFACTORY;
	if (plan->isKindOf(needed) || m_player->countObjects(MAKE_KINDOF_MASK(needed), KINDOFMASK_NONE) > 0)
		return FALSE;
	if (plan->isKindOf(KINDOF_FS_BARRACKS))
		return m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_FS_BARRACKS), KINDOFMASK_NONE) > 0;
	return TRUE;
}

// The opening's riders wait at home for their Helix or Chinook instead of going with the first waves.
Bool AIPlayer::airRaidRider(const Object *unit) const
{
	if (!m_airRaidOpening || !unit->isKindOf(KINDOF_INFANTRY) || !TheGameLogic->followsAIRules(AI_RULES_GUNSHIP_RUSH) ||
	    TheGameLogic->getFrame() >= 240u * LOGICFRAMES_PER_SECOND)
		return FALSE;
	const char *name = unit->getTemplate()->getName().str();
	return m_airRaidOpening == 1 ? strstr(name, "TankHunter") || strstr(name, "MiniGunner") : strstr(name, "MissileDefender") != nullptr;
}

Bool AIPlayer::queueRushUnit(const char *unitSuffix)
{
	for (const ThingTemplate *unit = TheThingFactory->firstTemplate(); unit; unit = unit->friend_getNextTemplate())
	{
		const AsciiString name = unit->getName();
		const size_t length = strlen(unitSuffix);
		if (!(unit->isKindOf(KINDOF_INFANTRY) || unit->isKindOf(KINDOF_VEHICLE) || unit->isKindOf(KINDOF_AIRCRAFT)) ||
			name.getLength() < length || strcmp(name.str() + name.getLength() - length, unitSuffix) != 0 ||
			!m_player->canBuild(unit))
			continue;
		if (queueMaverickDefaultTeamUnit(unit, FALSE))
			return TRUE;
	}
	return FALSE;
}

// GeneralsX @feature Codex 16/12/2026 Convert the World Series opening observations into faction-specific priorities.
void AIPlayer::doRushOpening()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	// The air raid of the opening keeps being trained a while after the rest of it: its Airfield can come late.
	const Bool gunshipRule = TheGameLogic->followsAIRules(AI_RULES_GUNSHIP_RUSH);
	const Bool late = now >= 150u*second;
	if (!m_baseCenterSet || now == 0 || now >= (gunshipRule ? 240u : 150u)*second || now % second != 0)
		return;

	const AsciiString side = m_player->getSide();
	const Bool usa = side.startsWith("America");
	const Bool china = side.startsWith("China");
	const Bool gla = side.startsWith("GLA");
	if (!usa && !china && !gla)
		return;

	const Int builders = m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_DOZER), KINDOFMASK_NONE);
	const Int supplies = m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_FS_SUPPLY_CENTER), KINDOFMASK_NONE);
	if (builders < (gla ? 4 : 2) && !late)
		queueDozer();

	if (builders >= (gla ? 4 : 2) && supplies > 0 && now >= (gla ? 24u : 15u)*second && now <= 65u*second)
	{
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != m_player || !obj->isKindOf(KINDOF_COMMANDCENTER) ||
				obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_SOLD) || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				continue;
			ProductionUpdateInterface *production = obj->getProductionUpdateInterface();
			if (!production || production->getProductionCount() > 0)
				break;
			for (BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext())
			{
				if (info->getObjectID() == obj->getID())
					info->setNumRebuilds(0);
			}
			TheBuildAssistant->sellObject(obj);
			break;
		}
	}

	const Bool chinaMirror = china && rushHasKnownOpponent("China");
	const Bool opposingAirForce = rushHasKnownOpponent("AmericaAirForceGeneral");
	Bool helixOpening = china && !chinaMirror && !opposingAirForce && !nuclearTankRush() &&
		(rushHasKnownOpponent("America") || rushHasKnownOpponent("GLA"));
	const Bool airMirror = side == "AmericaAirForceGeneral" && opposingAirForce;
	Bool chinookOpening = TheGameLogic->followsAIRules(AI_RULES_GUNSHIP_RUSH) && side == "AmericaAirForceGeneral" &&
		!opposingAirForce && !rushHasKnownOpponent("China") && (rushHasKnownOpponent("America") || rushHasKnownOpponent("GLA"));
	// Once chosen, the air raid stays: the enemy faced next may be one not seen yet.
	if (TheGameLogic->followsAIRules(AI_RULES_STEADY_AIR_RAID) && m_airRaidOpening != 0)
	{
		helixOpening = m_airRaidOpening == 1 && !nuclearTankRush();
		chinookOpening = m_airRaidOpening == 2;
	}
	const Bool helixGunners = gunshipRule && helixOpening && side == "ChinaInfantryGeneral";
	if (gunshipRule)
		m_airRaidOpening = helixOpening ? 1 : chinookOpening ? 2 : 0;
	if (supplies == 0 || !m_player->getCanBuildBase())
		return;
	const Int airfields = m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_FS_AIRFIELD), KINDOFMASK_NONE);
	auto helixUnits = [&]() {
		if (m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_AIRCRAFT), KINDOFMASK_NONE) == 0)
			queueRushUnit("VehicleHelix");
		queueRushUnit("InfantryTankHunter");
		if (helixGunners)
		{
			Int gunners = 0;
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				gunners += o->getControllingPlayer() == m_player && !o->isEffectivelyDead() && strstr(o->getTemplate()->getName().str(), "MiniGunner");
			if (gunners < rushHelixGunners())
				queueRushUnit("InfantryMiniGunner");
		}
	};
	// The Supply Center trains a plain Chinook and the Combat Chinook, whose riders fire. One Chinook is kept for
	// supplies; a Combat Chinook besides it raids.
	auto chinookUnits = [&]() {
		if (m_rushChinook == INVALID_ID)
		{
			Int chinooks = 0;
			Object *newest = nullptr;
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				if (o->getControllingPlayer() == m_player && !o->isEffectivelyDead() && o->isKindOf(KINDOF_AIRCRAFT) &&
				    strstr(o->getTemplate()->getName().str(), "VehicleChinook"))
				{
					++chinooks;
					const ContainModuleInterface *seats = o->getContain();
					if (seats && seats->isPassengerAllowedToFire() && (!newest || o->getID() > newest->getID()))
						newest = o;
				}
			if (chinooks >= 2 && newest)
			{
				m_rushChinook = newest->getID();
				if (TheGlobalData->m_aiTrace)
					printf("GX_GUNSHIP %u %d %d %s\n", now, m_player->getPlayerIndex(), int(newest->getID()), newest->getTemplate()->getName().str());
			}
			else
			{
				const Bool queued = queueRushUnit("AirF_AmericaVehicleChinook");
				if (TheGlobalData->m_aiTrace && now % (10u * second) == 0)
					printf("GX_GUNSHIP_ORDER %u %d %d %d\n", now, m_player->getPlayerIndex(), chinooks, int(queued));
			}
		}
	};
	if (late)
	{
		if (helixOpening && airfields > 0)
			helixUnits();
		else if (chinookOpening)
		{
			chinookUnits();
			queueRushUnit("InfantryMissileDefender");
		}
		return;
	}
	if (helixOpening || airMirror)
		queueRushStructure(KINDOF_FS_AIRFIELD, 1);
	if (!airMirror && (!helixOpening || airfields > 0 || now >= 80u*second))
		queueRushStructure(KINDOF_FS_WARFACTORY, rushWarFactoryLimit());
	// The Nuke tank rush pays for its second War Factory with a second Supply Center by the first.
	if (nuclearTankRush() && supplies == 1 && !hasPlannedSupplyCenter() &&
	    m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_FS_WARFACTORY), KINDOFMASK_NONE) > 0 &&
	    m_player->getMoney()->countMoney() >= 1500)
	{
		for (Object *center = TheGameLogic->getFirstObject(); center; center = center->getNextObject())
		{
			if (center->getControllingPlayer() == m_player && center->isKindOf(KINDOF_FS_SUPPLY_CENTER) &&
			    !center->isEffectivelyDead() && !center->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			{
				buildSpecificBuildingNearPosition(center->getTemplate()->getName(), center->getPosition());
				break;
			}
		}
	}

	if (usa)
	{
		if (airMirror)
			queueRushUnit("JetRaptor");
		else
		{
			if (chinookOpening)
				chinookUnits();
			// The Combat Chinook is paid for before any Humvee.
			if (!chinookOpening || m_rushChinook != INVALID_ID)
				queueRushUnit("VehicleHumvee");
			if (now >= 30u*second)
				queueRushUnit("InfantryMissileDefender");
		}
	}
	else if (gla)
	{
		if (now < 75u*second)
			queueRushUnit("VehicleTechnical");
		else if (!queueRushUnit("VehicleQuadCannon"))
			queueRushUnit("VehicleTechnical");
	}
	else if (helixOpening && airfields > 0)
		helixUnits();
	else if (TheGameLogic->usesWingFormation() && opposingAirForce)
		queueRushUnit("TankGattling");
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: the Nuke general rushes with tanks only; dying, they still blow up
	// supply trucks and workers.
	else if (nuclearTankRush())
	{
		queueRushUnit("TankBattleMaster");
		// Two Gattlings for the Chinooks at the enemy's supply pile, once the first Battlemasters are out.
		if (now >= 75u*second && supplyAmbushWanted())
		{
			Int gattlings = 0;
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				gattlings += o->getControllingPlayer() == m_player && !o->isEffectivelyDead() && strstr(o->getTemplate()->getName().str(), "TankGattling");
			if (gattlings < (TheGameLogic->followsAIRules(AI_RULES_AMBUSH_EACH_SUPPLY) ? m_ambushWanted : 2))
				queueRushUnit("TankGattling");
		}
	}
	else if (!queueRushUnit("VehicleListeningOutpost"))
	{
		queueRushUnit(TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES) ? "TankGattling" : "VehicleGattlingTank");
	}
}

static Real rushWeaponRange(const Object *obj, Int targetMask)
{
	Real range = 0.0f;
	for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
	{
		const Weapon *weapon = obj->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(slot));
		if (weapon && (weapon->getAntiMask() & targetMask))
			range = max<Real>(range, weapon->getAttackRange(obj));
	}
	return range;
}

static Real rushWeaponRangeWithPassengers(const Object *obj, Int targetMask = WEAPON_ANTI_GROUND)
{
	Real range = rushWeaponRange(obj, targetMask);
	const ContainModuleInterface *contain = obj->getContain();
	if (contain && contain->isPassengerAllowedToFire())
	{
		const ContainedItemsList *passengers = contain->getContainedItemsList();
		if (passengers)
		{
			for (Object *passenger : *passengers)
			{
				if (passenger && !passenger->isEffectivelyDead())
					range = max<Real>(range, rushWeaponRange(passenger, targetMask));
			}
		}
	}
	return range;
}

// GeneralsX @feature Codex 16/12/2026 Kite with the passengers' effective range and a clear retreat path.
Bool MaverickAI::rushKiteTransport(Object *unit, const Player *player, const AIInfluenceMap &influence)
{
	const ContainModuleInterface *contain = unit->getContain();
	if (!contain || !contain->isPassengerAllowedToFire() || contain->getContainCount() == 0)
		return FALSE;

	const Real range = rushWeaponRangeWithPassengers(unit);
	if (range <= 0.0f)
		return FALSE;
	const Coord3D &pos = *unit->getPosition();
	Object *target = nullptr;
	Real leastClearance = 0.0f;
	Real separation = 0.0f;
	Real targetRange = 0.0f;
	for (Object *enemy = TheGameLogic->getFirstObject(); enemy; enemy = enemy->getNextObject())
	{
		if (enemy->isEffectivelyDead() || enemy->isContained() || enemy->isKindOf(KINDOF_PROJECTILE) ||
			enemy->isKindOf(KINDOF_AIRCRAFT) || player->getRelationship(enemy->getTeam()) != ENEMIES ||
			!maverickKnowsAbout(enemy, player->getPlayerIndex()))
			continue;
		const Coord3D &other = *enemy->getPosition();
		const Real distSqr = sqr(pos.x - other.x) + sqr(pos.y - other.y);
		if (distSqr > sqr(range + 120.0f))
			continue;
		const Real enemyRange = rushWeaponRangeWithPassengers(enemy);
		if (enemyRange <= 0.0f)
			continue;
		const Real distance = WWMath::Sqrtf(distSqr);
		const Real clearance = distance - enemyRange - enemy->getGeometryInfo().getBoundingCircleRadius();
		if (!target || clearance < leastClearance)
		{
			target = enemy;
			leastClearance = clearance;
			separation = distance;
			targetRange = enemyRange;
		}
	}
	if (!target || separation < 1.0f)
		return FALSE;

	// If the ranges overlap, the general retreat and target-selection logic can still disengage.
	const Real hull = unit->getGeometryInfo().getBoundingCircleRadius();
	const Real targetHull = target->getGeometryInfo().getBoundingCircleRadius();
	const Real safeDistance = targetRange + hull + 24.0f;
	const Real firingDistance = range + targetHull - 14.0f;
	if (safeDistance + 10.0f >= firingDistance)
		return FALSE;
	AIUpdateInterface *ai = unit->getAI();
	if (separation >= safeDistance && separation <= firingDistance)
	{
		if (TheAI->pathfinder()->isAttackViewBlockedByObstacle(unit, pos, target, *target->getPosition()))
			return FALSE;
		const ContainedItemsList *passengers = contain->getContainedItemsList();
		Bool canFireFromHere = FALSE;
		if (passengers)
		{
			for (Object *passenger : *passengers)
			{
				AIUpdateInterface *gunner = passenger && !passenger->isEffectivelyDead() ? passenger->getAI() : nullptr;
				const Weapon *weapon = gunner ? passenger->getCurrentWeapon() : nullptr;
				if (!weapon || !(weapon->getAntiMask() & WEAPON_ANTI_GROUND) ||
					!weapon->isWithinAttackRange(passenger, target))
					continue;
				canFireFromHere = TRUE;
				if (ai->isMoving() || ai->isAttacking())
					ai->aiIdle(CMD_FROM_AI);
				if (!gunner->isAttacking() || gunner->getGoalObject() != target)
					gunner->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			}
		}
		return canFireFromHere;
	}
	// Leave normal pursuit and routing in control until the transport reaches firing range.
	if (separation > firingDistance)
		return FALSE;

	const Coord3D &other = *target->getPosition();
	const Coord3D *goal = ai->getGoalPosition();
	if (ai->isMoving() && !ai->isAttacking() && goal &&
		sqr(goal->x - other.x) + sqr(goal->y - other.y) > sqr(separation + 12.0f) &&
		sqr(goal->x - pos.x) + sqr(goal->y - pos.y) <= sqr(150.0f) &&
		influence.enemyAt(goal->x, goal->y) <= influence.enemyAt(pos.x, pos.y))
		return TRUE;

	const Real awayX = WWMath::Div_Safe(pos.x - other.x, separation, 0.0f);
	const Real awayY = WWMath::Div_Safe(pos.y - other.y, separation, 0.0f);
	const Real preferred = (safeDistance + firingDistance) * 0.5f;
	const Real step = max<Real>(32.0f, min<Real>(115.0f, preferred - separation));
	const Real currentThreat = influence.enemyAt(pos.x, pos.y);
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	for (Int turn : {0, -1, 1})
	{
		const Real side = Real(turn) * 0.65f;
		Coord3D next;
		next.x = pos.x + step*(awayX - side*awayY);
		next.y = pos.y + step*(awayY + side*awayX);
		if (next.x <= extent.lo.x + hull || next.x >= extent.hi.x - hull ||
			next.y <= extent.lo.y + hull || next.y >= extent.hi.y - hull)
			continue;
		next.z = TheTerrainLogic->getGroundHeight(next.x, next.y);
		if (influence.enemyAt(next.x, next.y) > currentThreat ||
			!TheAI->pathfinder()->isLinePassable(unit, ai->getLocomotorSet().getValidSurfaces(),
				unit->getLayer(), pos, next, FALSE, FALSE))
			continue;
		ai->aiMoveToPosition(&next, CMD_FROM_AI);
		return TRUE;
	}
	return FALSE;
}

void MaverickAI::rushUseHelix(Object *helix, Player *player, const Coord3D &home, const Coord3D *rally)
{
	AIUpdateInterface *ai = helix->getAI();
	ContainModuleInterface *contain = helix->getContain();
	if (!ai || !contain)
		return;
	// HelixContain only answers passenger-fire queries for a specific rider.
	// While empty, use the installed upgrade to decide whether to load infantry.
	const UpgradeTemplate *bunker = TheUpgradeCenter->findUpgrade("Upgrade_ChinaHelixBattleBunker");
	const UpgradeTemplate *infantryBunker = TheUpgradeCenter->findUpgrade("Upgrade_Infa_ChinaHelixBattleBunker");
	Bool bunkerReady = (bunker && helix->hasUpgrade(bunker)) || (infantryBunker && helix->hasUpgrade(infantryBunker));
	const CommandSet *commands = TheControlBar->findCommandSet(helix->getCommandSetString());
	for (Int i = 0; !bunkerReady && commands && i < MAX_COMMANDS_PER_SET; ++i)
	{
		const CommandButton *button = commands->getCommandButton(i);
		const UpgradeTemplate *upgrade = button && button->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE
			? button->getUpgradeTemplate() : nullptr;
		if (!upgrade || !strstr(upgrade->getUpgradeName().str(), "HelixBattleBunker"))
			continue;
		bunkerReady = helix->hasUpgrade(upgrade);
		ProductionUpdateInterface *production = helix->getProductionUpdateInterface();
		if (!bunkerReady && production && production->canQueueUpgrade(upgrade) == CANMAKE_OK)
			production->queueUpgrade(upgrade);
		break;
	}
	if (!bunkerReady)
		return;

	const Coord3D &pos = *helix->getPosition();
	// The Infantry general's Helix waits for its Minigunners as well as three Tank Hunters.
	const Bool withGunners = TheGameLogic->followsAIRules(AI_RULES_GUNSHIP_RUSH) && player->getSide() == "ChinaInfantryGeneral";
	const Int gunnersWanted = withGunners ? rushHelixGunners() : 0;
	Int huntersIn = 0, gunnersIn = 0;
	if (const ContainedItemsList *riders = contain->getContainedItemsList())
		for (Object *rider : *riders)
		{
			huntersIn += rider && strstr(rider->getTemplate()->getName().str(), "TankHunter") != nullptr;
			gunnersIn += rider && strstr(rider->getTemplate()->getName().str(), "MiniGunner") != nullptr;
		}
	// GeneralsX @bugfix ClaudeCode 23/12/2026 Janis: with two Minigunners wanted, Tank Hunters on their way filled
	// the seats kept for them, and a full Helix waited for good for a Minigunner that could not get in.
	const Bool steady = TheGameLogic->followsAIRules(AI_RULES_STEADY_AIR_RAID);
	const Bool full = steady && contain->getContainCount() >= UnsignedInt(contain->getContainMax());
	// Minigunners are waited for only while one is near and on its way (from the steady raid on: and can get in).
	Bool gunnerComing = FALSE;
	for (Object *o = TheGameLogic->getFirstObject(); withGunners && gunnersIn < gunnersWanted && o && !gunnerComing; o = o->getNextObject())
		gunnerComing = o->getControllingPlayer() == player && !o->isEffectivelyDead() && !o->isContained() &&
		    strstr(o->getTemplate()->getName().str(), "MiniGunner") &&
		    sqr(o->getPosition()->x - pos.x) + sqr(o->getPosition()->y - pos.y) <= sqr(650.0f) &&
		    (!steady || contain->isValidContainerFor(o, TRUE));
	if (full || (withGunners ? (huntersIn >= 3 && (gunnersIn >= gunnersWanted || !gunnerComing)) : contain->getContainCount() >= 3))
	{
		Object *target = nullptr;
		Real best = 0.0f;
		// Jets on the ground first, then an Airfield without jets, then supply trucks and workers.
		const Bool groundsJets = TheGameLogic->followsAIRules(AI_RULES_HELIX_GROUNDS_JETS);
		Int targetRank = 3;
		auto knownJetOf = [&](const Player *owner) {
			for (Object *jet = TheGameLogic->getFirstObject(); jet; jet = jet->getNextObject())
				if (jet->getControllingPlayer() == owner && jet->isKindOf(KINDOF_AIRCRAFT) && jet->isKindOf(KINDOF_CAN_ATTACK) &&
				    !jet->isEffectivelyDead() && maverickKnowsAbout(jet, player->getPlayerIndex()))
					return TRUE;
			return FALSE;
		};
		for (Object *enemy = TheGameLogic->getFirstObject(); enemy; enemy = enemy->getNextObject())
		{
			if (enemy->isEffectivelyDead() || enemy->isContained() || player->getRelationship(enemy->getTeam()) != ENEMIES ||
				!maverickKnowsAbout(enemy, player->getPlayerIndex()))
				continue;
			const Coord3D &other = *enemy->getPosition();
			const Real distance = sqr(pos.x - other.x) + sqr(pos.y - other.y);
			const Real threat = rushWeaponRangeWithPassengers(enemy, WEAPON_ANTI_AIRBORNE_VEHICLE);
			if (threat > 0.0f && distance <= sqr(threat + 55.0f))
			{
				const Coord3D *goal = ai->getGoalPosition();
				if (!ai->isMoving() || ai->isAttacking() || !goal ||
					sqr(goal->x - home.x) + sqr(goal->y - home.y) > sqr(15.0f))
				{
					ai->aiMoveToPosition(&home, CMD_FROM_AI);
					if (TheGlobalData->m_aiTrace && TheGameLogic->followsAIRules(AI_RULES_GUNSHIP_RUSH))
						printf("GX_HELIX_HOME %u %d %d %d %s\n", TheGameLogic->getFrame(), player->getPlayerIndex(), int(helix->getID()),
						       int(contain->getContainCount()), enemy->getTemplate()->getName().str());
				}
				return;
			}
			if (groundsJets)
			{
				Int rank = 3;
				if (enemy->isKindOf(KINDOF_AIRCRAFT) && enemy->isKindOf(KINDOF_CAN_ATTACK) && !enemy->isAirborneTarget())
					rank = 0;
				else if (enemy->isKindOf(KINDOF_FS_AIRFIELD) && !knownJetOf(enemy->getControllingPlayer()))
					rank = 1;
				else if (enemy->isKindOf(KINDOF_HARVESTER) || enemy->isKindOf(KINDOF_CASH_GENERATOR))
					rank = 2;
				if (rank < targetRank || (rank == targetRank && rank < 3 && distance < best))
				{
					target = enemy;
					best = distance;
					targetRank = rank;
				}
				continue;
			}
			if ((enemy->isKindOf(KINDOF_HARVESTER) || enemy->isKindOf(KINDOF_CASH_GENERATOR)) &&
				(!target || distance < best))
			{
				target = enemy;
				best = distance;
			}
		}
		// A jet on the ground or an empty Airfield is taken at once, even from another target.
		if (groundsJets && target && targetRank < 2 && ai->getGoalObject() != target && ai->getCurrentVictim() != target &&
		    !ai->isIdle())
			ai->aiIdle(CMD_FROM_AI);
		if (target && ai->isIdle())
		{
			ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace && TheGameLogic->followsAIRules(AI_RULES_GUNSHIP_RUSH))
				printf("GX_HELIX_HUNT %u %d %d %d %d %s\n", TheGameLogic->getFrame(), player->getPlayerIndex(), int(helix->getID()),
				       huntersIn, gunnersIn, target->getTemplate()->getName().str());
		}
		else if (ai->isIdle() && rally && sqr(pos.x - rally->x) + sqr(pos.y - rally->y) > sqr(180.0f))
			ai->aiMoveToPosition(rally, CMD_FROM_AI);
		return;
	}
	UnsignedInt spare = contain->getContainMax() - contain->getContainCount();
	Int gunnersBoarding = gunnersIn;
	// Riders already on their way take their seats now.
	for (Object *o = TheGameLogic->getFirstObject(); steady && o && spare > 0; o = o->getNextObject())
		if (o->getControllingPlayer() == player && !o->isEffectivelyDead() && !o->isContained() && o->getAI() &&
		    o->getAI()->getGoalObject() == helix)
		{
			--spare;
			gunnersBoarding += withGunners && strstr(o->getTemplate()->getName().str(), "MiniGunner") != nullptr;
		}
	// Seats kept for the Minigunners still to come.
	const UnsignedInt keep = UnsignedInt(max(0, gunnersWanted - (steady ? gunnersBoarding : gunnersIn)));
	UnsignedInt hunterSeats = spare > keep ? spare - keep : 0;
	for (Object *ally = TheGameLogic->getFirstObject(); ally && spare > 0; ally = ally->getNextObject())
	{
		const Bool gunnerKind = withGunners && strstr(ally->getTemplate()->getName().str(), "MiniGunner") != nullptr;
		if (ally->getControllingPlayer() != player || ally->isEffectivelyDead() || ally->isContained() ||
			!ally->isKindOf(KINDOF_INFANTRY) || !(gunnerKind || strstr(ally->getTemplate()->getName().str(), "TankHunter")) ||
			(gunnerKind && gunnersBoarding >= gunnersWanted) || (withGunners && !gunnerKind && hunterSeats == 0) ||
			!contain->isValidContainerFor(ally, TRUE))
			continue;
		AIUpdateInterface *gunner = ally->getAI();
		if (!gunner || gunner->isAttacking() ||
			(ally->getTeam() != player->getDefaultTeam() && !gunner->isIdle()) ||
			(steady && gunner->getGoalObject() == helix))
			continue;
		const Coord3D &candidate = *ally->getPosition();
		if (sqr(pos.x - candidate.x) + sqr(pos.y - candidate.y) <= sqr(650.0f))
		{
			if (gunner->getGoalObject() != helix)
				gunner->aiEnter(helix, CMD_FROM_AI);
			--spare;
			if (gunnerKind)
				++gunnersBoarding;
			else if (withGunners)
				--hunterSeats;
		}
	}
}

// GeneralsX @feature ClaudeCode 23/12/2026 Janis: Minigunners in the Infantry general's Helix, one by default. A
// replay played back for QA may ask for 0 to 2 (GX_QA_HELIX_GUNNERS), to compare; never read in a live game.
Int MaverickAI::rushHelixGunners()
{
	if (TheRecorder && TheRecorder->isPlaybackMode())
		if (const char *qa = getenv("GX_QA_HELIX_GUNNERS"))
			if (*qa >= '0' && *qa <= '2')
				return *qa - '0';
	return 1;
}

// GeneralsX @feature ClaudeCode 23/12/2026 Janis: the Air Force general's Chinook lets its riders fire. Filled with
// Missile Defenders at home, it hunts supply trucks and workers, hovering over them, and goes home from anti-air.
void MaverickAI::rushUseCombatChinook(Object *chinook, Player *player, const Coord3D &home, const Coord3D *rally)
{
	AIUpdateInterface *ai = chinook->getAI();
	ContainModuleInterface *contain = chinook->getContain();
	if (!ai || !contain)
		return;
	const Coord3D &pos = *chinook->getPosition();
	const Coord3D *goal = ai->getGoalPosition();
	auto moveTo = [&](const Coord3D &to, Real slack) {
		if (!ai->isMoving() || !goal || sqr(goal->x - to.x) + sqr(goal->y - to.y) > sqr(slack))
			ai->aiMoveToPosition(&to, CMD_FROM_AI);
	};
	if (contain->getContainCount() >= 5)
	{
		Object *target = nullptr;
		Real best = 0.0f;
		for (Object *enemy = TheGameLogic->getFirstObject(); enemy; enemy = enemy->getNextObject())
		{
			if (enemy->isEffectivelyDead() || enemy->isContained() || player->getRelationship(enemy->getTeam()) != ENEMIES ||
				!maverickKnowsAbout(enemy, player->getPlayerIndex()))
				continue;
			const Coord3D &other = *enemy->getPosition();
			const Real distance = sqr(pos.x - other.x) + sqr(pos.y - other.y);
			const Real threat = rushWeaponRangeWithPassengers(enemy, WEAPON_ANTI_AIRBORNE_VEHICLE);
			if (threat > 0.0f && distance <= sqr(threat + 80.0f))
			{
				moveTo(home, 15.0f);
				if (TheGlobalData->m_aiTrace && (!goal || sqr(goal->x - home.x) + sqr(goal->y - home.y) > sqr(15.0f)))
					printf("GX_GUNSHIP_HOME %u %d %d %s\n", TheGameLogic->getFrame(), player->getPlayerIndex(), int(chinook->getID()),
					       enemy->getTemplate()->getName().str());
				return;
			}
			if ((enemy->isKindOf(KINDOF_HARVESTER) || enemy->isKindOf(KINDOF_DOZER)) && !enemy->isKindOf(KINDOF_AIRCRAFT) &&
				(!target || distance < best))
			{
				target = enemy;
				best = distance;
			}
		}
		if (target)
		{
			if (TheGlobalData->m_aiTrace && (!goal || sqr(goal->x - target->getPosition()->x) + sqr(goal->y - target->getPosition()->y) > sqr(60.0f)))
				printf("GX_GUNSHIP_HUNT %u %d %d %s\n", TheGameLogic->getFrame(), player->getPlayerIndex(), int(chinook->getID()),
				       target->getTemplate()->getName().str());
			moveTo(*target->getPosition(), 60.0f);
		}
		else if (rally)
			moveTo(*rally, 180.0f);
		return;
	}
	// Loading at home: the Supply Center would send it after boxes otherwise.
	if (sqr(pos.x - home.x) + sqr(pos.y - home.y) > sqr(250.0f))
		moveTo(home, 60.0f);
	UnsignedInt spare = contain->getContainMax() - contain->getContainCount();
	for (Object *ally = TheGameLogic->getFirstObject(); ally && spare > 0; ally = ally->getNextObject())
	{
		if (ally->getControllingPlayer() != player || ally->isEffectivelyDead() || ally->isContained() ||
			!ally->isKindOf(KINDOF_INFANTRY) || !strstr(ally->getTemplate()->getName().str(), "MissileDefender") ||
			!contain->isValidContainerFor(ally, TRUE))
			continue;
		AIUpdateInterface *rider = ally->getAI();
		if (!rider || rider->isAttacking() || (ally->getTeam() != player->getDefaultTeam() && !rider->isIdle()))
			continue;
		const Coord3D &candidate = *ally->getPosition();
		if (sqr(pos.x - candidate.x) + sqr(pos.y - candidate.y) <= sqr(900.0f))
		{
			if (rider->getGoalObject() != chinook)
				rider->aiEnter(chinook, CMD_FROM_AI);
			--spare;
		}
	}
}

void MaverickAI::rushUseRaptor(Object *raptor, const Player *player)
{
	AIUpdateInterface *ai = raptor->getAI();
	const Weapon *weapon = raptor->getCurrentWeapon();
	if (!ai || !weapon || !ai->isIdle() || weapon->getRemainingAmmo() == 0)
		return;

	Object *target = nullptr;
	Real targetScore = 0.0f;
	const Coord3D &position = *raptor->getPosition();
	for (Object *enemy = TheGameLogic->getFirstObject(); enemy; enemy = enemy->getNextObject())
	{
		if (enemy->isEffectivelyDead() || enemy->isContained() || !enemy->isKindOf(KINDOF_AIRCRAFT) ||
			player->getRelationship(enemy->getTeam()) != ENEMIES || !maverickKnowsAbout(enemy, player->getPlayerIndex()) ||
			(TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES) &&
			 (!wingEligibleTarget(enemy) || !wingIsHelicopter(enemy) || TheGameLogic->isNoRushProtected(enemy, player))) ||
			raptor->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, enemy, CMD_FROM_AI) < ATTACKRESULT_POSSIBLE_AFTER_MOVING)
			continue;
		const Coord3D &other = *enemy->getPosition();
		const Real score = sqr(position.x - other.x) + sqr(position.y - other.y);
		if (!target || score < targetScore)
		{
			target = enemy;
			targetScore = score;
		}
	}
	if (target)
		ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
}

// Spend spare production on gaps in the field army, using only known contacts.
// held: money kept for a building on top of the usual reserve (0 before the income with army rules).
void AIPlayer::trainCounters(UnsignedInt held)
{
	const UnsignedInt cash = m_player->getMoney()->countMoney();
	const Bool preparing = preparingArmy();
	const Bool rebuilding = isRushAI() && rushIsStalled(m_player);
	const Int style = openingStyle(m_player);
	const UnsignedInt reserve = (preparing ? 600u : (rebuilding || style == 1 ? 1800u : 1000u)) + held;
	if (cash <= reserve || (TheGameLogic->isNoRushEconomyPhase() && !preparing))
		return;

	Int air = 0, armor = 0, infantry = 0, fortifications = 0;
	Int aa = 0, antiArmor = 0, antiInfantry = 0, siege = 0;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->isContained() || obj->isKindOf(KINDOF_PROJECTILE))
			continue;
		if (obj->getControllingPlayer() == m_player)
		{
			if (!obj->isKindOf(KINDOF_CAN_ATTACK) || obj->isKindOf(KINDOF_STRUCTURE))
				continue;
			const ThingTemplate *t = obj->getTemplate();
			aa += maverickTemplateCanAttackAir(t);
			antiArmor += maverickTemplatePreferredAgainst(t, KINDOF_VEHICLE);
			antiInfantry += maverickTemplatePreferredAgainst(t, KINDOF_INFANTRY);
			siege += maverickIsLongRangeSiege(obj);
		}
		else if (m_player->getRelationship(obj->getTeam()) == ENEMIES &&
			maverickKnowsAbout(obj, m_player->getPlayerIndex()))
		{
			if (obj->isKindOf(KINDOF_FS_AIRFIELD) || obj->isKindOf(KINDOF_AIRCRAFT))
				++air;
			else if (obj->isKindOf(KINDOF_FS_BASE_DEFENSE))
				++fortifications;
			else if (obj->isKindOf(KINDOF_CAN_ATTACK) && !obj->isKindOf(KINDOF_STRUCTURE))
			{
				armor += obj->isKindOf(KINDOF_VEHICLE);
				infantry += obj->isKindOf(KINDOF_INFANTRY);
			}
		}
	}

	Int airGap = max(0, 2 * air - aa);
	Int armorGap = max(0, armor - antiArmor);
	Int infantryGap = max(0, (infantry + 1) / 2 - antiInfantry);
	Int siegeGap = max(0, (fortifications + 1) / 2 - siege);
	// GeneralsX @feature ClaudeCode 23/12/2026 Janis: from the counter-army rule on, the gaps are the money worth of the
	// remembered enemy army we have no answer for, one step per $1.5k and two at most; later the artillery the
	// defences call for. (One step per $800 without a cap pushed every spare dollar into counters, and lost.)
	const Bool lateArtillery = TheGameLogic->followsAIRules(AI_RULES_LATE_ARTILLERY);
	if (TheGameLogic->followsAIRules(AI_RULES_COUNTER_ARMY))
	{
		const CounterNeeds needs = counterNeeds();
		airGap = min(2, Int(needs.air / 1500.0f));
		armorGap = min(2, Int(needs.armor / 1500.0f));
		infantryGap = min(2, Int(needs.infantry / 1500.0f));
		if (lateArtillery && TheGameLogic->getFrame() >= 600u * LOGICFRAMES_PER_SECOND)
			siegeGap = needs.siege;
	}
	if (!airGap && !armorGap && !infantryGap && !siegeGap && !preparing && cash < 5500)
		return;

	Int bestScore = 0;
	const ThingTemplate *best = nullptr;
	for (const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate())
	{
		if (!t->isKindOf(KINDOF_CAN_ATTACK) || t->isKindOf(KINDOF_STRUCTURE) || t->isKindOf(KINDOF_AIRCRAFT) ||
			t->isKindOf(KINDOF_DOZER) || t->isKindOf(KINDOF_HARVESTER) || t->isKindOf(KINDOF_PROJECTILE) ||
			(!t->isKindOf(KINDOF_VEHICLE) && !t->isKindOf(KINDOF_INFANTRY)) || !m_player->canBuild(t))
			continue;
		const Int cost = t->calcCostToBuild(m_player);
		if (cost <= 0 || cost + reserve > cash)
			continue;
		Int score = 0;
		if (maverickTemplateCanAttackAir(t)) score += 6 * airGap;
		if (maverickTemplatePreferredAgainst(t, KINDOF_VEHICLE)) score += 4 * armorGap;
		if (maverickTemplatePreferredAgainst(t, KINDOF_INFANTRY)) score += 4 * infantryGap;
		const AsciiString templateName = t->getName();
		const char *name = templateName.str();
		if (strstr(name, "Tomahawk") || strstr(name, "InfernoCannon") || strstr(name, "NukeCannon") ||
			strstr(name, "SCUDLauncher") || strstr(name, "RocketBuggy") || (lateArtillery && strstr(name, "ScudLauncher")))
			score += (lateArtillery ? 8 : 5) * siegeGap;
		if (t->isKindOf(KINDOF_VEHICLE) && (preparing || cash >= 5500))
			score += (style == 2 ? 2 : 1);
		if (cash >= 6500 && t->isKindOf(KINDOF_INFANTRY) && (armorGap || airGap || maverickTemplatePreferredAgainst(t, KINDOF_VEHICLE)))
			++score;
		if (score <= 0 || unwantedUnit(t))
			continue;
		Object *factory = findMaverickUnitFactory(t);
		if (!factory)
			continue;
		const Int queued = factory->getProductionUpdateInterface()->getProductionCount();
		if (queued > (cash >= 8500 ? 1 : 0))
			continue;
		score = score * 2 + (queued == 0 ? 1 : 0);
		if (score <= bestScore)
			continue;
		bestScore = score;
		best = t;
	}
	if (best && queueMaverickDefaultTeamUnit(best))
		m_strategy = "Training counters";
}
