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

// AIPlayerArmyIntel.cpp //////////////////////////////////////////////////////////////////////////
// GeneralsX @feature ClaudeCode 23/12/2026 Janis: what the AI knows of the enemy's army. Units are seen only now and
// then, when they attack or a scout passes; remembering them lets attack timing weigh the enemy's whole army and
// production train counters for it, rather than for what happens to be in sight.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"

using namespace MaverickAI;

static Bool armyUnit(const Object *o)
{
	return !o->isEffectivelyDead() && !o->isKindOf(KINDOF_STRUCTURE) && !o->isKindOf(KINDOF_PROJECTILE) &&
	    o->isKindOf(KINDOF_CAN_ATTACK) && !o->isKindOf(KINDOF_DOZER) && !o->isKindOf(KINDOF_HARVESTER) &&
	    !o->isKindOf(KINDOF_DRONE) && o->getControllingPlayer() != nullptr;
}

static Real healthShare(const Object *o)
{
	const BodyModuleInterface *body = o->getBodyModule();
	return body && body->getMaxHealth() > 0.0f ? max(0.0f, min(1.0f, body->getHealth() / body->getMaxHealth())) : 1.0f;
}

Bool MaverickAI::maverickIsArtilleryTemplate(const ThingTemplate *t)
{
	const char *name = t->getName().str();
	return strstr(name, "Tomahawk") || strstr(name, "InfernoCannon") || strstr(name, "NukeCannon") ||
	    strstr(name, "SCUDLauncher") || strstr(name, "ScudLauncher") || strstr(name, "RocketBuggy");
}

void AIPlayer::rememberEnemyArmy(UnsignedInt now)
{
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	if (!TheGameLogic->followsAIRules(AI_RULES_WEIGH_WHOLE_ARMY) || now / second == (now - second / 2) / second)
		return;
	const Int me = m_player->getPlayerIndex();
	const UnsignedInt forget = 300u * LOGICFRAMES_PER_SECOND;
	for (ArmySighting &s : m_sightings)
	{
		if (s.id == INVALID_ID)
			continue;
		const Object *o = TheGameLogic->findObjectByID(s.id);
		// Gone (its death is seen on the kill), switched sides, or not seen for long.
		if (!o || o->isEffectivelyDead() || m_player->getRelationship(o->getTeam()) != ENEMIES || now - s.seen > forget)
			s = ArmySighting();
	}
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (!armyUnit(o) || o->isContained() || m_player->getRelationship(o->getTeam()) != ENEMIES || !maverickKnowsAbout(o, me))
			continue;
		// Its own slot, else a free one, else the one seen longest ago.
		ArmySighting *slot = nullptr, *free = nullptr, *oldest = nullptr;
		for (ArmySighting &s : m_sightings)
		{
			if (s.id == o->getID()) { slot = &s; break; }
			if (s.id == INVALID_ID) { if (!free) free = &s; }
			else if (!oldest || s.seen < oldest->seen) oldest = &s;
		}
		if (!slot)
			slot = free ? free : oldest;
		slot->id = o->getID();
		slot->owner = o->getControllingPlayer()->getPlayerIndex();
		slot->value = Real(o->getTemplate()->calcCostToBuild(o->getControllingPlayer())) * healthShare(o);
		slot->pos = *o->getPosition();
		slot->seen = now;
		slot->kinds = (o->isKindOf(KINDOF_VEHICLE) ? SEEN_VEHICLE : 0) | (o->isKindOf(KINDOF_INFANTRY) ? SEEN_INFANTRY : 0) |
		    (o->isKindOf(KINDOF_AIRCRAFT) ? SEEN_AIRCRAFT : 0) | (maverickIsLongRangeSiege(o) ? SEEN_ARTILLERY : 0) |
		    (maverickIsPureAASupport(o) ? SEEN_ANTI_AIR_ONLY : 0);
	}
}

Real AIPlayer::rememberedArmy(Int owner, const Coord3D *nearPos, Real radius, UnsignedInt kinds) const
{
	Real sum = 0.0f;
	for (const ArmySighting &s : m_sightings)
	{
		if (s.id == INVALID_ID || (owner >= 0 && s.owner != owner) || (kinds && !(s.kinds & kinds)) ||
		    (nearPos && wingDist(s.pos, *nearPos) > sqr(radius)))
			continue;
		sum += s.value;
	}
	return sum;
}

// What a wave on this target has to beat: the defences around it, the owner's whole army as we remember it, and
// other enemies' units near it. Guns that only shoot aircraft barely touch a ground wave.
Real AIPlayer::attackThreat(const Object *target) const
{
	if (!target || !target->getControllingPlayer())
		return 0.0f;
	const Int owner = target->getControllingPlayer()->getPlayerIndex();
	const Coord3D &at = *target->getPosition();
	Real threat = 0.0f;
	for (const ArmySighting &s : m_sightings)
	{
		if (s.id == INVALID_ID || (s.owner != owner && wingDist(s.pos, at) > sqr(1500.0f)))
			continue;
		threat += s.value * (s.kinds & SEEN_ANTI_AIR_ONLY ? 0.3f : 1.0f);
	}
	const Int me = m_player->getPlayerIndex();
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (!o->isKindOf(KINDOF_STRUCTURE) || o->isEffectivelyDead() || !o->isKindOf(KINDOF_CAN_ATTACK) ||
		    o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || m_player->getRelationship(o->getTeam()) != ENEMIES ||
		    wingDist(*o->getPosition(), at) > sqr(750.0f) || maverickIsPureAASupport(o) || maverickGroundReach(o) <= 0.0f ||
		    !maverickKnowsAbout(o, me))
			continue;
		threat += Real(o->getTemplate()->calcCostToBuild(o->getControllingPlayer())) * healthShare(o);
	}
	return threat;
}

// Our ground army that can fight, by what it cost and how healthy it is.
Real AIPlayer::groundForce() const
{
	Real force = 0.0f;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || !armyUnit(o) || o->isContained() || !o->getAI() ||
		    o->isKindOf(KINDOF_AIRCRAFT) || maverickGroundReach(o) <= 0.0f)
			continue;
		force += maverickCombatPower(o) * healthShare(o);
	}
	return force;
}

// The part of the army a wave on this target would bring: healthy idle units, and whatever is fighting near it already.
// The rest is busy elsewhere and would not be there.
Real AIPlayer::readyForce(const Coord3D &target) const
{
	Real force = 0.0f;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || !armyUnit(o) || o->isContained() || !o->getAI() ||
		    o->isKindOf(KINDOF_AIRCRAFT) || maverickGroundReach(o) <= 0.0f)
			continue;
		const Real hp = healthShare(o);
		if ((o->getAI()->isIdle() && hp >= 0.7f) || wingDist(*o->getPosition(), target) <= sqr(1500.0f))
			force += maverickCombatPower(o) * hp;
	}
	return force;
}

// Money worth of each kind of enemy army we have no answer for yet, and the artillery we lack for the defences.
AIPlayer::CounterNeeds AIPlayer::counterNeeds() const
{
	CounterNeeds needs;
	const Bool artillery = TheGameLogic->followsAIRules(AI_RULES_LATE_ARTILLERY) &&
	    TheGameLogic->getFrame() >= 600u * LOGICFRAMES_PER_SECOND;
	const Int me = m_player->getPlayerIndex();
	Real antiArmor = 0.0f, antiInfantry = 0.0f, antiAir = 0.0f;
	Int defences = 0, guns = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead())
			continue;
		if (o->getControllingPlayer() == m_player)
		{
			if (!armyUnit(o))
				continue;
			const ThingTemplate *t = o->getTemplate();
			const Real value = maverickCombatPower(o) * healthShare(o);
			if (maverickTemplateCanAttackAir(t)) antiAir += value;
			if (maverickTemplatePreferredAgainst(t, KINDOF_VEHICLE)) antiArmor += value;
			if (maverickTemplatePreferredAgainst(t, KINDOF_INFANTRY)) antiInfantry += value;
			if (maverickIsArtilleryTemplate(t)) ++guns;
		}
		else if (o->isKindOf(KINDOF_STRUCTURE) && m_player->getRelationship(o->getTeam()) == ENEMIES && maverickKnowsAbout(o, me))
		{
			// An airfield is aircraft to come.
			if (o->isKindOf(KINDOF_FS_AIRFIELD))
			{
				needs.air += 1200.0f;
				++needs.aircraft;
			}
			if (o->isKindOf(KINDOF_FS_BASE_DEFENSE) && maverickGroundReach(o) > 0.0f && !maverickIsPureAASupport(o))
				++defences;
		}
	}
	for (const ArmySighting &s : m_sightings)
	{
		if (s.id == INVALID_ID)
			continue;
		if (s.kinds & SEEN_AIRCRAFT) { needs.air += s.value * 1.2f; ++needs.aircraft; }
		else if (s.kinds & SEEN_VEHICLE) { needs.armor += s.value; ++needs.vehicles; }
		else if (s.kinds & SEEN_INFANTRY) { needs.infantry += s.value * 0.7f; ++needs.foot; }
	}
	needs.air = max(0.0f, needs.air - antiAir);
	needs.armor = max(0.0f, needs.armor - antiArmor);
	needs.infantry = max(0.0f, needs.infantry - antiInfantry);
	if (artillery && defences >= 2)
		needs.siege = max(0, min(6, max(2, (defences + 1) / 2)) - guns);
	return needs;
}
