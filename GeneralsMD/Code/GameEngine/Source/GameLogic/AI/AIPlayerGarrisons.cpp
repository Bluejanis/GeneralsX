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
