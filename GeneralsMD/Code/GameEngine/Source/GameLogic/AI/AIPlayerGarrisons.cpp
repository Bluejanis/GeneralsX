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

// AIPlayerGarrisons.cpp ////////////////////////////////////////////////////////////////////////
// GeneralsX @feature ClaudeCode 23/12/2026 Janis: China lost its Gattlings to a building full of rocket soldiers.
// A garrison is cleared by weapons that kill the people inside, or destroyed from beyond its reach by artillery.
// Clearers (and artillery) near a garrison go for it, two per building; other vehicles that are hit from inside back
// off instead of trading with it; with neither at hand the AI trains the cheapest one.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"
#include "GameLogic/Module/DumbProjectileBehavior.h"
#include "GameLogic/Module/MissileAIUpdate.h"

using namespace MaverickAI;

static Bool clearsGarrison(const ThingTemplate *tmpl)
{
	if (!tmpl)
		return FALSE;
	const WeaponTemplateSetVector &sets = tmpl->getWeaponTemplateSets();
	for (size_t s = 0; s < sets.size(); ++s)
		for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
		{
			const WeaponTemplate *wt = sets[s].getNth((WeaponSlotType)slot);
			// Only damage that reaches the people inside, and flame from vehicles (Dragon Tank); a Rebel's toxin rounds do not.
			if (wt && (wt->getDamageType() == DAMAGE_KILL_GARRISONED ||
			           (wt->getDamageType() == DAMAGE_FLAME && tmpl->isKindOf(KINDOF_VEHICLE))))
				return TRUE;
		}
	return strstr(tmpl->getName().str(), "TankMicrowave") != nullptr;
}

// The engine kills the people inside through occupant-killing damage (flash-bangs, Microwave) or shells and missiles
// that kill occupants on impact (toxins, flame, neutron shells). Weapons merely allowed to target a garrison (Gattlings)
// only shoot the walls.
static Bool weaponClears(const WeaponTemplate *wt)
{
	if (!wt || !(wt->getAntiMask() & WEAPON_ANTI_GROUND))
		return FALSE;
	if (wt->getDamageType() == DAMAGE_KILL_GARRISONED)
		return TRUE;
	const ThingTemplate *shell = wt->getProjectileTemplate();
	if (!shell)
		return FALSE;
	const ModuleInfo &modules = shell->getBehaviorModuleInfo();
	for (Int i = 0; i < modules.getCount(); ++i)
	{
		const AsciiString &name = modules.getNthName(i);
		const ModuleData *data = modules.getNthData(i);
		if (name == "DumbProjectileBehavior" && data &&
		    static_cast<const DumbProjectileBehaviorModuleData *>(data)->m_garrisonHitKillCount > 0)
			return TRUE;
		if (name == "MissileAIUpdate" && data && static_cast<const MissileAIUpdateModuleData *>(data)->m_garrisonHitKillCount > 0)
			return TRUE;
	}
	return FALSE;
}

// The slot of a weapon this unit carries now that clears a garrison (a Ranger's flash-bangs once upgraded), or -1.
static Int clearingSlot(const Object *o)
{
	for (Int slot = PRIMARY_WEAPON; slot < WEAPONSLOT_COUNT; ++slot)
	{
		const Weapon *w = o->getWeaponInWeaponSlot((WeaponSlotType)slot);
		if (w && weaponClears(w->getTemplate()))
			return slot;
	}
	return -1;
}

// What a factory can train that clears a garrison out of the box, or outranges it (artillery).
static Bool trainedClearer(const ThingTemplate *tmpl)
{
	const char *name = tmpl->getName().str();
	if (strstr(name, "Tomahawk") || strstr(name, "InfernoCannon") || strstr(name, "NukeCannon") ||
	    strstr(name, "SCUDLauncher") || strstr(name, "ScudLauncher") || strstr(name, "RocketBuggy"))
		return TRUE;
	const WeaponTemplateSetVector &sets = tmpl->getWeaponTemplateSets();
	for (Int slot = 0; !sets.empty() && slot < WEAPONSLOT_COUNT; ++slot)
		if (weaponClears(sets[0].getNth((WeaponSlotType)slot)))
			return TRUE;
	return FALSE;
}

// Before the weapon data was read, a name-and-damage guess picked clearers and only the main weapon was used.
static Bool garrisonClearer(const Object *o, Int *slot)
{
	*slot = PRIMARY_WEAPON;
	if (!TheGameLogic->followsAIRules(AI_RULES_GARRISON_WEAPON_DATA))
		return clearsGarrison(o->getTemplate());
	*slot = clearingSlot(o);
	return *slot >= 0 || maverickIsLongRangeSiege(o);
}

static Bool trainableClearer(const ThingTemplate *tmpl)
{
	return TheGameLogic->followsAIRules(AI_RULES_GARRISON_WEAPON_DATA) ? trainedClearer(tmpl) : clearsGarrison(tmpl);
}

static Bool occupiedGarrison(const Object *o)
{
	const ContainModuleInterface *contain = o->getContain();
	return o->isKindOf(KINDOF_STRUCTURE) && contain && contain->isGarrisonable() && contain->getContainCount() > 0 &&
	       !contain->isImmuneToClearBuildingAttacks();
}

void AIPlayer::handleGarrisons()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_GARRISON_HANDLING) || !m_baseCenterSet)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	if ((now + 13 * m_player->getPlayerIndex()) % second != 0)
		return;
	const Int me = m_player->getPlayerIndex();
	Object *garrisons[16];
	Int count = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o && count < 16; o = o->getNextObject())
		if (!o->isEffectivelyDead() && m_player->getRelationship(o->getTeam()) == ENEMIES && occupiedGarrison(o) &&
		    maverickKnowsAbout(o, me))
			garrisons[count++] = o;
	if (count == 0)
		return;

	Int clearing[16] = {};
	Bool threatening[16] = {};
	Bool haveClearer = FALSE;
	// Clearers already on their way count first, so the same building does not draw everyone.
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		Int ignored;
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || !o->getAI() || !garrisonClearer(o, &ignored))
			continue;
		haveClearer = TRUE;
		const Object *victim = o->getAI()->getCurrentVictim();
		for (Int g = 0; victim && g < count; ++g)
			clearing[g] += victim == garrisons[g];
	}
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || o->isContained() || !o->getAI() ||
		    o->isKindOf(KINDOF_AIRCRAFT) || o->isKindOf(KINDOF_STRUCTURE) || o->isKindOf(KINDOF_DOZER) || o->isKindOf(KINDOF_HARVESTER) ||
		    (!o->isKindOf(KINDOF_VEHICLE) && !o->isKindOf(KINDOF_INFANTRY)))
			continue;
		AIUpdateInterface *ai = o->getAI();
		const BodyModuleInterface *body = o->getBodyModule();
		const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr;
		const DamageInfo *info = body ? body->getLastDamageInfo() : nullptr;
		const Object *source = info && hit && *hit + 2 * second >= now ? TheGameLogic->findObjectByID(info->in.m_sourceID) : nullptr;
		const Object *shooter = source ? source->getContainedBy() : nullptr;
		Int nearest = -1;
		Real best = sqr(1000.0f);
		for (Int g = 0; g < count; ++g)
		{
			const Real d = wingDist(*o->getPosition(), *garrisons[g]->getPosition());
			if (shooter == garrisons[g])
				threatening[g] = TRUE;
			if (d < best) { best = d; nearest = g; }
		}
		if (nearest < 0)
			continue;
		Object *garrison = garrisons[nearest];
		Int slot;
		if (garrisonClearer(o, &slot))
		{
			if (ai->getCurrentVictim() == garrison || clearing[nearest] >= 2 || (!ai->isIdle() && ai->getCurrentVictim()) ||
			    o->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, garrison, CMD_FROM_AI) < ATTACKRESULT_POSSIBLE_AFTER_MOVING)
				continue;
			if (slot > PRIMARY_WEAPON)
				o->setWeaponLock((WeaponSlotType)slot, LOCKED_TEMPORARILY);
			ai->aiAttackObject(garrison, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			++clearing[nearest];
			if (TheGlobalData->m_aiTrace)
				printf("GX_GARRISON_CLEAR %u %d %d %s %d %s\n", now, me, int(o->getID()), o->getTemplate()->getName().str(),
				       int(garrison->getID()), garrison->getTemplate()->getName().str());
			continue;
		}
		// Hit from inside a building it cannot clear: step out of its reach rather than trade shots with walls.
		if (!shooter || shooter != garrison || !o->isKindOf(KINDOF_VEHICLE) || body->getHealth() >= 0.85f * body->getMaxHealth())
			continue;
		const Coord3D *g = garrison->getPosition();
		const Real dx = o->getPosition()->x - g->x, dy = o->getPosition()->y - g->y;
		const Real len = max(1.0f, WWMath::Sqrtf(dx * dx + dy * dy));
		Coord3D out = { g->x + dx / len * 380.0f, g->y + dy / len * 380.0f, 0.0f };
		out.z = TheTerrainLogic->getGroundHeight(out.x, out.y);
		ai->aiMoveToPosition(&out, CMD_FROM_AI);
		if (TheGlobalData->m_aiTrace)
			printf("GX_GARRISON_AVOID %u %d %d %s %d\n", now, me, int(o->getID()), o->getTemplate()->getName().str(), int(garrison->getID()));
	}

	if (TheGameLogic->followsAIRules(AI_RULES_BUSTERS_AND_DROPS))
		clearGarrisonsFromAir(garrisons, count, threatening);

	// Nobody to clear a building that is shooting our army: train the cheapest clearer, at most every 30 s.
	Bool needed = FALSE;
	for (Int g = 0; g < count; ++g)
		needed |= threatening[g] && clearing[g] == 0;
	if (!needed || haveClearer || now < m_garrisonClearerOrdered + 30 * second || m_player->getMoney()->countMoney() < 2000)
		return;
	const ThingTemplate *cheapest = nullptr;
	for (const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate())
		if ((t->isKindOf(KINDOF_VEHICLE) || t->isKindOf(KINDOF_INFANTRY)) && !t->isKindOf(KINDOF_AIRCRAFT) &&
		    m_player->canBuild(t) && trainableClearer(t) && findFactory(t, true) &&
		    (!cheapest || t->calcCostToBuild(m_player) < cheapest->calcCostToBuild(m_player)))
			cheapest = t;
	if (cheapest && queueMaverickDefaultTeamUnit(cheapest))
	{
		m_garrisonClearerOrdered = now;
		if (TheGlobalData->m_aiTrace)
			printf("GX_GARRISON_TRAIN %u %d %s\n", now, me, cheapest->getName().str());
	}
}

// GeneralsX @feature ClaudeCode 23/12/2026 Janis: Stealth Fighters with Bunker Busters and Chinook combat drops clear
// buildings too. Only buildings shooting our army, and only where few anti-air guns can reach the aircraft.
static Int antiAirNear(const Player *player, const Coord3D &at, Real radius)
{
	Int guns = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (!o->isEffectivelyDead() && player->getRelationship(o->getTeam()) == ENEMIES && wingAA(o) &&
		    wingDist(*o->getPosition(), at) <= sqr(radius) && maverickKnowsAbout(o, player->getPlayerIndex()))
			++guns;
	return guns;
}

void AIPlayer::clearGarrisonsFromAir(Object **garrisons, Int count, const Bool *threatening)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	const Int me = m_player->getPlayerIndex();

	// Bunker Busters: one parked Stealth Fighter per building that shoots our army.
	const UpgradeTemplate *busters = TheUpgradeCenter->findUpgrade("Upgrade_AmericaBunkerBusters");
	Bool haveFighter = FALSE, wanted = FALSE;
	for (Object *jet = TheGameLogic->getFirstObject(); jet; jet = jet->getNextObject())
	{
		if (jet->getControllingPlayer() != m_player || jet->isEffectivelyDead() || !jet->getAI() ||
		    !strstr(jet->getTemplate()->getName().str(), "StealthFighter"))
			continue;
		haveFighter = TRUE;
		const ObjectID id = jet->getID();
		if (!busters || !m_player->hasUpgradeComplete(busters) || !jet->getAI()->isIdle() || wingGuardAssigned(id) ||
		    id == m_wingBomber || id == m_busterReserveJet || waitsForVolley(id))
			continue;
		for (Int g = 0; g < count; ++g)
		{
			if (!threatening[g])
				continue;
			wanted = TRUE;
			Bool taken = FALSE;
			for (Object *o = TheGameLogic->getFirstObject(); o && !taken; o = o->getNextObject())
				taken = o != jet && o->getControllingPlayer() == m_player && o->isKindOf(KINDOF_AIRCRAFT) && o->getAI() &&
				        o->getAI()->getCurrentVictim() == garrisons[g];
			if (taken || antiAirNear(m_player, *garrisons[g]->getPosition(), 500.0f) > 1 ||
			    jet->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, garrisons[g], CMD_FROM_AI) < ATTACKRESULT_POSSIBLE_AFTER_MOVING)
				continue;
			jet->getAI()->aiAttackObject(garrisons[g], NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_GARRISON_BUST %u %d %d %d %s\n", now, me, int(id), int(garrisons[g]->getID()),
				       garrisons[g]->getTemplate()->getName().str());
			break;
		}
	}
	if (haveFighter && busters && !m_player->hasUpgradeComplete(busters) && m_player->getMoney()->countMoney() >= 2500)
		for (Int g = 0; g < count; ++g)
			if (threatening[g])
			{
				buildUpgrade("Upgrade_AmericaBunkerBusters");
				break;
			}
	(void)wanted;

	// Combat drop under way: launch when the riders are in, give up after 40 s or once the building is empty.
	if (m_dropChinook != INVALID_ID)
	{
		Object *chinook = TheGameLogic->findObjectByID(m_dropChinook);
		Object *target = TheGameLogic->findObjectByID(m_dropTarget);
		const Bool gone = !chinook || chinook->isEffectivelyDead() || !chinook->getAI() || !chinook->getContain();
		const Bool over = gone || !target || target->isEffectivelyDead() || !occupiedGarrison(target) ||
		    m_player->getRelationship(target->getTeam()) != ENEMIES || now > m_dropUntil;
		if (over)
		{
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				if (o->getControllingPlayer() == m_player && o->getAI() && o->getAI()->getEnterTarget() == chinook && chinook)
					o->getAI()->aiIdle(CMD_FROM_AI);
			if (!gone && !m_dropLaunched && chinook->getContain()->getContainCount() > 0)
				chinook->getAI()->aiEvacuate(FALSE, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_DROP_END %u %d %d %d\n", now, me, int(m_dropChinook), int(m_dropLaunched));
			m_dropChinook = m_dropTarget = INVALID_ID;
			m_dropLaunched = FALSE;
			return;
		}
		if (m_dropLaunched)
			return;
		Int boarding = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			boarding += o->getControllingPlayer() == m_player && o->getAI() && o->getAI()->getEnterTarget() == chinook;
		const Int aboard = chinook->getContain()->getContainCount();
		if ((aboard >= 3 && boarding == 0) || (aboard >= 1 && now >= m_dropStart + 25 * second))
		{
			chinook->getAI()->aiCombatDrop(target, *target->getPosition(), CMD_FROM_AI);
			m_dropLaunched = TRUE;
			m_dropUntil = now + 40 * second;
			if (TheGlobalData->m_aiTrace)
				printf("GX_DROP_GO %u %d %d %d %d %s\n", now, me, int(chinook->getID()), aboard, int(target->getID()),
				       target->getTemplate()->getName().str());
		}
		return;
	}
	if (now < m_dropStart + 60 * second && m_dropStart)
		return;

	// A new drop: a building shooting our army with no anti-air near it, a Chinook to spare, three idle infantry by it.
	Object *target = nullptr;
	for (Int g = 0; g < count && !target; ++g)
		if (threatening[g] && antiAirNear(m_player, *garrisons[g]->getPosition(), 600.0f) == 0)
			target = garrisons[g];
	if (!target)
		return;
	Object *chinooks[8];
	Int fleet = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o && fleet < 8; o = o->getNextObject())
		if (o->getControllingPlayer() == m_player && !o->isEffectivelyDead() && o->getAI() && o->getContain() &&
		    strstr(o->getTemplate()->getName().str(), "Chinook") && o->getContain()->getContainCount() == 0)
			chinooks[fleet++] = o;
	// An idle one first; a supply run is only broken off by a side with three Chinooks or more.
	Object *chinook = nullptr;
	for (Int i = 0; i < fleet && !chinook; ++i)
		if (chinooks[i]->getAI()->isIdle())
			chinook = chinooks[i];
	Real best = FLT_MAX;
	for (Int i = 0; i < fleet && !chinook && fleet >= 3; ++i)
	{
		const Real d = wingDist(*chinooks[i]->getPosition(), m_baseCenter);
		if (d < best) { best = d; chinook = chinooks[i]; }
	}
	if (!chinook)
		return;
	Object *riders[5];
	Int crew = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o && crew < 5; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || o->isContained() || !o->getAI() ||
		    !o->getAI()->isIdle() || !o->isKindOf(KINDOF_INFANTRY) || !o->isKindOf(KINDOF_CAN_ATTACK) ||
		    maverickGroundReach(o) <= 0.0f || wingDist(*o->getPosition(), *chinook->getPosition()) > sqr(900.0f) ||
		    !chinook->getContain()->isValidContainerFor(o, TRUE))
			continue;
		const ObjectID id = o->getID();
		const BodyModuleInterface *body = o->getBodyModule();
		if (id == m_capturerID || id == m_hijackerID || id == m_scoutID[0] || id == m_scoutID[1] || isOilCapturer(id) ||
		    activeCaptureTarget(o) != INVALID_ID || wingGuardAssigned(id) || o->isKindOf(KINDOF_MONEY_HACKER) ||
		    (body && body->getHealth() < 0.6f * body->getMaxHealth()))
			continue;
		riders[crew++] = o;
	}
	if (crew < 3)
		return;
	chinook->getAI()->aiIdle(CMD_FROM_AI);
	for (Int i = 0; i < crew; ++i)
		riders[i]->getAI()->aiEnter(chinook, CMD_FROM_AI);
	m_dropChinook = chinook->getID();
	m_dropTarget = target->getID();
	m_dropStart = now;
	m_dropUntil = now + 40 * second;
	m_dropLaunched = FALSE;
	if (TheGlobalData->m_aiTrace)
		printf("GX_DROP_LOAD %u %d %d %d %d %s\n", now, me, int(chinook->getID()), crew, int(target->getID()),
		       target->getTemplate()->getName().str());
}
