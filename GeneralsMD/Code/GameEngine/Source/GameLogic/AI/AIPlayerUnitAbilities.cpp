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

// AIPlayerUnitAbilities.cpp ///////////////////////////////////////////////////////////////////
// Units press their own ability buttons: rocket pods, sniping crews, laser missiles, vehicle hacks.
///////////////////////////////////////////////////////////////////////////////////////////////////

// GeneralsX @feature ClaudeCode 19/12/2026 A player fires these by hand; the AI never did. EA's skirmish
// scripts press a few of them for some teams, Comanche rocket pods and Black Lotus's vehicle hack never.
// Zero Hour Reforged gave the idea. The decision holds no state, so saved games keep their format.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"
#include "Common/ActionManager.h"

using namespace MaverickAI;

namespace
{
// How far Jarmen Kell walks for a dozer, Overlord or Emperor.
const Real KELL_HUNT_REACH = 1200.0f;

enum AbilityKind
{
	ABILITY_NONE,
	ABILITY_AREA,		// a weapon only a button fires, at the ground: Comanche rocket pods, Dragon fire wall
	ABILITY_SHOT,		// a weapon only a button fires, at a vehicle: Jarmen Kell's crew shot, the ECM tank
	ABILITY_LASER,		// Missile Defender's laser-guided missiles
	ABILITY_HACK		// Black Lotus shuts a vehicle down
};

struct Ability
{
	AbilityKind kind = ABILITY_NONE;
	const CommandButton *button = nullptr;
	SpecialPowerModuleInterface *power = nullptr;
	Weapon *weapon = nullptr;
	Real reach = 0.0f;
};

struct Enemy
{
	Object *obj;
	Real worth;
	Bool vehicle;
	Bool structure;
};

Bool upgradeReady(const Object *unit, const CommandButton *button)
{
	const UpgradeTemplate *upgrade = button->getUpgradeTemplate();
	if (!(button->getOptions() & NEED_UPGRADE) || !upgrade)
		return TRUE;
	if (upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER)
		return unit->getControllingPlayer() && unit->getControllingPlayer()->hasUpgradeComplete(upgrade);
	return unit->hasUpgrade(upgrade);
}

// The first button of the unit that is ready to press now.
Ability readyAbility(Object *unit)
{
	Ability found;
	const CommandSet *set = TheControlBar->findCommandSet(unit->getCommandSetString());
	for (Int i = 0; set && i < MAX_COMMANDS_PER_SET; ++i)
	{
		const CommandButton *button = set->getCommandButton(i);
		if (!button || (button->getOptions() & SCRIPT_ONLY) || !upgradeReady(unit, button))
			continue;
		const UnsignedInt options = button->getOptions();
		if (button->getCommandType() == GUI_COMMAND_FIRE_WEAPON)
		{
			if (options & (USES_MINE_CLEARING_WEAPONSET | NEED_TARGET_NEUTRAL_OBJECT | NEED_TARGET_ALLY_OBJECT))
				continue;
			const WeaponSlotType slot = button->getWeaponSlot();
			Weapon *weapon = unit->getWeaponInWeaponSlot(slot);
			// A slot the unit may pick by itself already fires.
			if (!weapon || (unit->getWeaponInWeaponSlotCommandSourceMask(slot) & (1 << CMD_FROM_AI)) ||
			    weapon->getStatus() != READY_TO_FIRE || weapon->getRemainingAmmo() == 0)
				continue;
			const AbilityKind kind = (options & NEED_TARGET_POS) ? ABILITY_AREA :
			    (options & NEED_TARGET_ENEMY_OBJECT) ? ABILITY_SHOT : ABILITY_NONE;
			if (kind == ABILITY_NONE)
				continue;
			found.kind = kind;
			found.button = button;
			found.weapon = weapon;
			found.reach = weapon->getAttackRange(unit);
			return found;
		}
		if (button->getCommandType() != GUI_COMMAND_SPECIAL_POWER || !button->getSpecialPowerTemplate())
			continue;
		const SpecialPowerType type = button->getSpecialPowerTemplate()->getSpecialPowerType();
		const AbilityKind kind = type == SPECIAL_MISSILE_DEFENDER_LASER_GUIDED_MISSILES ? ABILITY_LASER :
		    type == SPECIAL_BLACKLOTUS_DISABLE_VEHICLE_HACK ? ABILITY_HACK : ABILITY_NONE;
		SpecialPowerModuleInterface *power = kind != ABILITY_NONE ? unit->findSpecialPowerModuleInterface(type) : nullptr;
		const SpecialAbilityUpdate *update = power ? unit->findSpecialAbilityUpdate(type) : nullptr;
		if (!power || !update || update->isActive() || !power->isReady())
			continue;
		found.kind = kind;
		found.button = button;
		found.power = power;
		// StartAbilityRange in the data: 200 for the laser, 150 for the hack.
		found.reach = kind == ABILITY_LASER ? 200.0f : 150.0f;
		return found;
	}
	return found;
}

Bool hurtsAllies(const Player *player, const Coord3D &at, Real radius)
{
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || o->isContained() || o->isKindOf(KINDOF_STRUCTURE) || o->isAirborneTarget())
			continue;
		if (o->getControllingPlayer() != player && player->getRelationship(o->getTeam()) != ALLIES)
			continue;
		if (wingDist(*o->getPosition(), at) < sqr(radius))
			return TRUE;
	}
	return FALSE;
}
}

void AIPlayer::doUnitAbilities()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_UNIT_ABILITIES) || !m_player || !m_player->isPlayableSide() || !m_baseCenterSet)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if ((now + 3 * m_player->getPlayerIndex()) % LOGICFRAMES_PER_SECOND != 0)
		return;

	// Rocket pods cost little once the Comanches are there.
	const UpgradeTemplate *pods = TheUpgradeCenter->findUpgrade("Upgrade_ComancheRocketPods");
	Int comanches = 0;
	Object *casters[48];
	Int numCasters = 0;
	std::vector<Enemy> enemies;
	const Int me = m_player->getPlayerIndex();
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || o->isContained() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			continue;
		if (o->getControllingPlayer() == m_player)
		{
			if (o->isKindOf(KINDOF_STRUCTURE) || !o->getAI())
				continue;
			if (strstr(o->getTemplate()->getName().str(), "Comanche"))
				++comanches;
			if (numCasters < 48 && !o->isDisabled() && !o->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
				casters[numCasters++] = o;
		}
		else if (m_player->getRelationship(o->getTeam()) == ENEMIES && maverickKnowsAbout(o, me) &&
		         !o->testStatus(OBJECT_STATUS_STEALTHED) && !o->isAirborneTarget())
		{
			const Player *owner = o->getControllingPlayer();
			const Real worth = owner ? INT_TO_REAL(o->getTemplate()->calcCostToBuild(owner)) : 0.0f;
			const Bool vehicle = o->isKindOf(KINDOF_VEHICLE) && !o->isKindOf(KINDOF_DRONE) && !o->isKindOf(KINDOF_AIRCRAFT);
			if (worth > 0.0f)
				enemies.push_back({o, worth, vehicle, o->isKindOf(KINDOF_STRUCTURE)});
		}
	}
	if (pods && comanches >= 2 && !m_player->hasUpgradeComplete(pods) && !m_player->hasUpgradeInProduction(pods) &&
	    m_player->getMoney()->countMoney() >= 1500)
		buildUpgrade("Upgrade_ComancheRocketPods");
	if (enemies.empty())
		return;
	const Bool stealDozers = TheGameLogic->followsAIRules(AI_RULES_HIT_AND_RUN);
	// GeneralsX @feature ClaudeCode 20/12/2026 Janis: Jarmen Kell goes for dozers, Overlords and Emperors first. Hidden
	// on the move, he walks up to one he knows of further away, round the stealth detectors.
	const Bool hunt = TheGameLogic->followsAIRules(AI_RULES_STEALTH_HUNT);

	for (Int c = 0; c < numCasters; ++c)
	{
		Object *unit = casters[c];
		AIUpdateInterface *ai = unit->getAI();
		// A unit on its way somewhere without a fight is travelling or retreating: leave it be. A hidden Kell
		// still snipes what he passes, and while he reloads he creeps up on the prize he is after.
		const Bool travelling = ai->isMoving() && !ai->getCurrentVictim();
		const Bool hiddenKell = hunt && movesUnseen(unit) && strstr(unit->getTemplate()->getName().str(), "JarmenKell");
		if (travelling && !hiddenKell)
			continue;
		const Ability ability = readyAbility(unit);
		if (ability.kind == ABILITY_NONE)
		{
			if (hiddenKell && ai->isIdle())
				stalkPrize(unit);
			continue;
		}
		const Coord3D &pos = *unit->getPosition();
		const Real reach = ability.reach + 20.0f;
		const Bool stalker = hunt && ability.kind == ABILITY_SHOT && movesUnseen(unit);
		Object *best = nullptr;
		Real bestWorth = 0.0f;
		Bool bestFar = FALSE;
		for (const Enemy &e : enemies)
		{
			const Real distSqr = wingDist(*e.obj->getPosition(), pos);
			const Bool prize = e.obj->isKindOf(KINDOF_DOZER) || strstr(e.obj->getTemplate()->getName().str(), "Overlord") ||
			    strstr(e.obj->getTemplate()->getName().str(), "Emperor");
			const Bool distant = distSqr > sqr(reach);
			if (distant && (travelling || !(stalker && prize && distSqr < sqr(KELL_HUNT_REACH) && !detectorNear(*e.obj->getPosition(), 300.0f))))
				continue;
			Real worth = 0.0f;
			switch (ability.kind)
			{
				case ABILITY_AREA:
					// What the volley's spread covers around this one.
					for (const Enemy &n : enemies)
						if (wingDist(*n.obj->getPosition(), *e.obj->getPosition()) < sqr(60.0f))
							worth += n.worth;
					break;
				case ABILITY_SHOT:
					worth = e.vehicle && ability.weapon->estimateWeaponDamage(unit, e.obj) > 0.0f ? e.worth : 0.0f;
					// From 183 a sniped dozer is crewed by one of ours and builds its army's buildings for us.
					if (worth > 0.0f && stealDozers && e.obj->isKindOf(KINDOF_DOZER))
						worth *= 4.0f;
					// An Overlord or Emperor is worth about as much as a dozer; one further away less, by the walk.
					if (worth > 0.0f && hunt && prize && !e.obj->isKindOf(KINDOF_DOZER))
						worth *= 2.0f;
					if (distant)
						worth -= sqrtf(distSqr);
					break;
				case ABILITY_LASER:
					worth = e.vehicle ? e.worth : (e.structure ? e.worth * 0.5f : 0.0f);
					break;
				case ABILITY_HACK:
					worth = e.vehicle && !e.obj->isDisabled() ? e.worth : 0.0f;
					break;
				default:
					break;
			}
			// A vehicle worth a shot within reach goes first: the rifle reloads on the walk to the prize.
			const Int rank = !distant && worth >= 400.0f ? 1 : 0;
			const Int bestRank = best && !bestFar && bestWorth >= 400.0f ? 1 : 0;
			if (worth > 0.0f && (rank > bestRank || (rank == bestRank && worth > bestWorth)))
			{
				best = e.obj;
				bestWorth = worth;
				bestFar = distant;
			}
		}
		// A volley of rockets is worth a tank or a building, not a lone soldier.
		if (!best || bestWorth < (ability.kind == ABILITY_AREA ? 700.0f : 400.0f))
			continue;
		const Coord3D &at = *best->getPosition();
		if (ability.kind == ABILITY_AREA)
		{
			if (hurtsAllies(m_player, at, 70.0f))
				continue;
			unit->doCommandButtonAtPosition(ability.button, &at, CMD_FROM_AI);
		}
		else if (bestFar && (ai->getCurrentVictim() == best || ai->getGoalObject() == best || sneakTo(unit, at)))
			continue;
		else
			unit->doCommandButtonAtObject(ability.button, best, CMD_FROM_AI);
		if (TheGlobalData->m_aiTrace)
			printf("GX_ABILITY %u %d %d %s %d %s %.0f\n", now, me, int(unit->getID()), unit->getTemplate()->getName().str(),
			       int(best->getID()), best->getTemplate()->getName().str(), bestWorth);
	}
}

namespace
{
// The protection a hacker would meet: armed known enemies near the building, or anything that sees stealth.
Bool guarded(const Player *player, const Object *target)
{
	const Int me = player->getPlayerIndex();
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o == target || o->isEffectivelyDead() || o->isContained() || player->getRelationship(o->getTeam()) != ENEMIES ||
		    !maverickKnowsAbout(o, me) || o->isKindOf(KINDOF_AIRCRAFT))
			continue;
		const Real dSqr = wingDist(*o->getPosition(), *target->getPosition());
		if (o->isKindOf(KINDOF_CAN_ATTACK) && !o->isKindOf(KINDOF_DOZER) && dSqr < sqr(420.0f))
			return TRUE;
		if (maverickTemplateHasModule(o->getTemplate(), "StealthDetectorUpdate") && dSqr < sqr(500.0f))
			return TRUE;
	}
	return FALSE;
}

// The nearest armed known enemy close enough to shoot a Lotus who has been seen.
const Object *threatenedBy(const Player *player, const Coord3D &pos, Real range)
{
	const Int me = player->getPlayerIndex();
	const Object *nearest = nullptr;
	Real nearestSqr = sqr(range);
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || !o->isKindOf(KINDOF_CAN_ATTACK) || o->isKindOf(KINDOF_DOZER) ||
		    player->getRelationship(o->getTeam()) != ENEMIES || !maverickKnowsAbout(o, me))
			continue;
		const Real dSqr = wingDist(*o->getPosition(), pos);
		if (dSqr < nearestSqr)
		{
			nearest = o;
			nearestSqr = dSqr;
		}
	}
	return nearest;
}

// Stealth only helps where nothing on the way detects it.
Bool routeWatched(const Player *player, const Coord3D &from, const Coord3D &to)
{
	const Int me = player->getPlayerIndex();
	const Real length = sqrtf(wingDist(from, to));
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || player->getRelationship(o->getTeam()) != ENEMIES || !maverickKnowsAbout(o, me) ||
		    !maverickTemplateHasModule(o->getTemplate(), "StealthDetectorUpdate"))
			continue;
		for (Real step = 0.0f; step <= length; step += 150.0f)
		{
			const Coord3D at = maverickComputeOffsetToward(from, to, step);
			if (wingDist(at, *o->getPosition()) < sqr(450.0f))
				return TRUE;
		}
	}
	return FALSE;
}

// Aircraft of the owner standing on the airfield: without it they can neither rearm nor repair.
Int parkedAircraft(const Object *airfield)
{
	Int parked = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->getControllingPlayer() == airfield->getControllingPlayer() && o->isKindOf(KINDOF_AIRCRAFT) && !o->isAirborneTarget() &&
		    wingDist(*o->getPosition(), *airfield->getPosition()) < sqr(90.0f))
			++parked;
	return parked;
}

const CommandButton *powerButton(const Object *unit, SpecialPowerType type)
{
	const CommandSet *set = TheControlBar->findCommandSet(unit->getCommandSetString());
	for (Int i = 0; set && i < MAX_COMMANDS_PER_SET; ++i)
	{
		const CommandButton *button = set->getCommandButton(i);
		if (button && button->getCommandType() == GUI_COMMAND_SPECIAL_POWER && button->getSpecialPowerTemplate() &&
		    button->getSpecialPowerTemplate()->getSpecialPowerType() == type)
			return button;
	}
	return nullptr;
}
}

// GeneralsX @feature ClaudeCode 19/12/2026 Janis's uses for Black Lotus: stealthed, she slips into a base and
// steals cash from an unguarded supply building or captures an unguarded Command Center or Supply Stash
// (their dozer builds that army's tech for us, see AIPlayerForeignTech.cpp), an airfield with planes on it,
// a war factory or a power plant. Each takes about 13 seconds, so only where nobody guards it.
void AIPlayer::doLotusMissions()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_HIT_AND_RUN) || !m_baseCenterSet || !m_player->getSide().startsWith("China"))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	if ((now + 13 * m_player->getPlayerIndex()) % second != 0)
		return;
	const Int me = m_player->getPlayerIndex();

	Object *lotus = nullptr;
	for (Object *o = TheGameLogic->getFirstObject(); o && !lotus; o = o->getNextObject())
		if (o->getControllingPlayer() == m_player && !o->isEffectivelyDead() && o->getAI() &&
		    o->findSpecialPowerModuleInterface(SPECIAL_BLACKLOTUS_CAPTURE_BUILDING))
			lotus = o;
	if (!lotus)
	{
		// One Lotus from minute 6 when the money is there.
		Int queued = 0;
		const ThingTemplate *type = (now + 13 * me) % (10 * second) == 0 && now >= 360 * second &&
		    m_player->getMoney()->countMoney() >= 3000 ? buildableUnit("BlackLotus", &queued) : nullptr;
		if (type && !queued && queueMaverickDefaultTeamUnit(type, FALSE) && TheGlobalData->m_aiTrace)
			printf("GX_LOTUS_TRAIN %u %d\n", now, me);
		return;
	}
	if (lotus->isContained() || lotus->isDisabled())
		return;
	// Janis: once spotted she steps out of danger and sight, mostly away from the threat and a little
	// towards home, then looks for a quieter way from there.
	AIUpdateInterface *lotusAI = lotus->getAI();
	const Coord3D &pos = *lotus->getPosition();
	const Bool seen = !lotus->testStatus(OBJECT_STATUS_STEALTHED) || lotus->testStatus(OBJECT_STATUS_DETECTED);
	const Object *threat = seen && !isInOwnBase(&pos) ? threatenedBy(m_player, pos, 350.0f) : nullptr;
	if (threat)
	{
		Coord3D away = {pos.x - threat->getPosition()->x, pos.y - threat->getPosition()->y, 0.0f};
		Coord3D home = {m_baseCenter.x - pos.x, m_baseCenter.y - pos.y, 0.0f};
		const Real awayLen = max(1.0f, sqrtf(sqr(away.x) + sqr(away.y)));
		const Real homeLen = max(1.0f, sqrtf(sqr(home.x) + sqr(home.y)));
		Coord3D dir = {0.7f * away.x / awayLen + 0.3f * home.x / homeLen, 0.7f * away.y / awayLen + 0.3f * home.y / homeLen, 0.0f};
		const Real dirLen = max(0.01f, sqrtf(sqr(dir.x) + sqr(dir.y)));
		Coord3D to = {pos.x + 300.0f * dir.x / dirLen, pos.y + 300.0f * dir.y / dirLen, 0.0f};
		to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
		// Off the map or behind a cliff: straight towards home instead.
		if (!TheAI->pathfinder()->clientSafeQuickDoesPathExist(lotusAI->getLocomotorSet(), &pos, &to))
			to = maverickComputeOffsetToward(pos, m_baseCenter, 300.0f);
		// GeneralsX @feature ClaudeCode 19/12/2026 Janis: rather the quietest way out of every known gun's reach.
		Coord3D out;
		if (TheGameLogic->followsAIRules(AI_RULES_SAFE_ROUTES) && fallbackPoint(lotus, m_baseCenter, &out))
			to = out;
		m_lotusWayUntil = 0;
		const Bool fresh = !lotusAI->isMoving();
		lotusAI->aiMoveToPosition(&to, CMD_FROM_AI);
		if (fresh && TheGlobalData->m_aiTrace)
			printf("GX_LOTUS_RETREAT %u %d %d %.0f %.0f from %s\n", now, me, int(lotus->getID()), pos.x, pos.y,
			       threat->getTemplate()->getName().str());
		return;
	}
	if (lotus->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
		return;
	// On her way round a detector: she keeps to it until she is there.
	if (now < m_lotusWayUntil && lotusAI->isMoving() && wingDist(pos, m_lotusWay) > sqr(100.0f))
		return;
	m_lotusWayUntil = 0;
	static const SpecialPowerType kHacks[] = { SPECIAL_BLACKLOTUS_CAPTURE_BUILDING, SPECIAL_BLACKLOTUS_STEAL_CASH_HACK,
	                                           SPECIAL_BLACKLOTUS_DISABLE_VEHICLE_HACK };
	for (SpecialPowerType type : kHacks)
	{
		const SpecialAbilityUpdate *update = lotus->findSpecialAbilityUpdate(type);
		if (update && update->isActive())
			return;
	}
	SpecialPowerModuleInterface *capture = lotus->findSpecialPowerModuleInterface(SPECIAL_BLACKLOTUS_CAPTURE_BUILDING);
	SpecialPowerModuleInterface *steal = lotus->findSpecialPowerModuleInterface(SPECIAL_BLACKLOTUS_STEAL_CASH_HACK);
	const CommandButton *captureButton = powerButton(lotus, SPECIAL_BLACKLOTUS_CAPTURE_BUILDING);
	const CommandButton *stealButton = powerButton(lotus, SPECIAL_BLACKLOTUS_STEAL_CASH_HACK);
	const Bool canCapture = capture && capture->isReady() && captureButton;
	const Bool canSteal = steal && steal->isReady() && stealButton;
	if (!canCapture && !canSteal)
		return;

	Object *best = nullptr;
	const CommandButton *bestButton = nullptr;
	Real bestWorth = 0.0f;
	// GeneralsX @feature ClaudeCode 19/12/2026 Janis: a target behind a detector is not given up at once:
	// the best of them, if worth more, gets a way round it.
	const Bool detours = TheGameLogic->followsAIRules(AI_RULES_SAFE_ROUTES);
	Object *watched = nullptr;
	Real watchedWorth = 0.0f;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (!o->isKindOf(KINDOF_STRUCTURE) || o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ||
		    m_player->getRelationship(o->getTeam()) != ENEMIES || !maverickKnowsAbout(o, me) || o->isKindOf(KINDOF_FS_BASE_DEFENSE))
			continue;
		Real captureWorth = 0.0f;
		if (canCapture)
		{
			Bool trainsDozer = FALSE;
			const CommandSet *set = TheControlBar->findCommandSet(o->getCommandSetString());
			for (Int i = 0; set && i < MAX_COMMANDS_PER_SET && !trainsDozer; ++i)
			{
				const CommandButton *button = set->getCommandButton(i);
				const ThingTemplate *unit = button ? button->getThingTemplate() : nullptr;
				trainsDozer = unit && button->getCommandType() == GUI_COMMAND_UNIT_BUILD && unit->isKindOf(KINDOF_DOZER) && isForeign(unit);
			}
			captureWorth = trainsDozer ? 3000.0f :
			    o->isKindOf(KINDOF_FS_AIRFIELD) ? 800.0f + 600.0f * parkedAircraft(o) :
			    o->isKindOf(KINDOF_FS_WARFACTORY) ? 1600.0f :
			    o->isKindOf(KINDOF_FS_POWER) ? 1400.0f : 0.0f;
		}
		const Real stealWorth = canSteal && o->isKindOf(KINDOF_CASH_GENERATOR) ? 1200.0f : 0.0f;
		const Real distSqr = wingDist(*o->getPosition(), *lotus->getPosition());
		const Real worth = max(captureWorth, stealWorth) - 0.3f * sqrtf(distSqr);
		// A long walk through enemy ground ends in a detector sooner or later.
		if (detours && worth > max(bestWorth, watchedWorth) && distSqr <= sqr(2000.0f) && !guarded(m_player, o) &&
		    routeWatched(m_player, *lotus->getPosition(), *o->getPosition()))
		{
			const CommandButton *button = captureWorth >= stealWorth ? captureButton : stealButton;
			if (TheActionManager->canDoSpecialPowerAtObject(lotus, o, CMD_FROM_AI, button->getSpecialPowerTemplate(), button->getOptions()))
			{
				watched = o;
				watchedWorth = worth;
			}
			continue;
		}
		if (worth <= bestWorth || distSqr > sqr(2000.0f) || guarded(m_player, o) ||
		    routeWatched(m_player, *lotus->getPosition(), *o->getPosition()))
			continue;
		const CommandButton *button = captureWorth >= stealWorth ? captureButton : stealButton;
		if (!TheActionManager->canDoSpecialPowerAtObject(lotus, o, CMD_FROM_AI, button->getSpecialPowerTemplate(), button->getOptions()))
			continue;
		best = o;
		bestButton = button;
		bestWorth = worth;
	}
	Coord3D way;
	if (watched && watchedWorth > bestWorth && watchedWorth >= 300.0f &&
	    detourWaypoint(lotus, *watched->getPosition(), TRUE, &way) &&
	    !routeWatched(m_player, pos, way) && !routeWatched(m_player, way, *watched->getPosition()))
	{
		lotusAI->aiMoveToPosition(&way, CMD_FROM_AI);
		m_lotusWay = way;
		m_lotusWayUntil = now + 60 * second;
		if (TheGlobalData->m_aiTrace)
			printf("GX_LOTUS_DETOUR %u %d %d %d %s %.0f %.0f\n", now, me, int(lotus->getID()), int(watched->getID()),
			       watched->getTemplate()->getName().str(), way.x, way.y);
		return;
	}
	if (!best || bestWorth < 300.0f)
		return;
	lotus->doCommandButtonAtObject(bestButton, best, CMD_FROM_AI);
	if (TheGlobalData->m_aiTrace)
		printf("GX_LOTUS %u %d %d %s %d %s %.0f\n", now, me, int(lotus->getID()), bestButton == captureButton ? "capture" : "steal",
		       int(best->getID()), best->getTemplate()->getName().str(), bestWorth);
	m_strategy = "Lotus mission";
}

// Jarmen Kell reloading walks up to the best dozer, Overlord or Emperor within his hunting reach that no known
// detector watches, round the detectors, and waits hidden next to it for his rifle.
void AIPlayer::stalkPrize(Object *kell)
{
	const Int me = m_player->getPlayerIndex();
	const Coord3D &pos = *kell->getPosition();
	Object *prize = nullptr;
	Real bestWorth = 0.0f;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || !o->isKindOf(KINDOF_VEHICLE) || o->isAirborneTarget() ||
		    m_player->getRelationship(o->getTeam()) != ENEMIES || !maverickKnowsAbout(o, me))
			continue;
		const Bool dozer = o->isKindOf(KINDOF_DOZER);
		if (!dozer && !strstr(o->getTemplate()->getName().str(), "Overlord") && !strstr(o->getTemplate()->getName().str(), "Emperor"))
			continue;
		const Real distSqr = wingDist(*o->getPosition(), pos);
		const Real worth = 4000.0f - sqrtf(distSqr);
		if (distSqr < sqr(200.0f))
			return;	// already beside one, waiting for the rifle
		if (distSqr > sqr(KELL_HUNT_REACH) || worth <= bestWorth || detectorNear(*o->getPosition(), 300.0f))
			continue;
		prize = o;
		bestWorth = worth;
	}
	if (!prize)
		return;
	Coord3D beside = maverickComputeOffsetToward(*prize->getPosition(), pos, 170.0f);
	beside.z = TheTerrainLogic->getGroundHeight(beside.x, beside.y);
	if (sneakTo(kell, beside))
		return;
	kell->getAI()->aiMoveToPosition(&beside, CMD_FROM_AI);
	if (TheGlobalData->m_aiTrace)
		printf("GX_KELL_STALK %u %d %d %d %s\n", TheGameLogic->getFrame(), me, int(kell->getID()), int(prize->getID()), prize->getTemplate()->getName().str());
}
