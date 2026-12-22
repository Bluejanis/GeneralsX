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

// AIPlayerMassStrike.cpp //////////////////////////////////////////////////////////////////////
// Superweapon aim at the densest enemy group.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"

using namespace MaverickAI;


// Aim at the densest group of enemy units and buildings across all opponents.
Bool AIPlayer::findMassStrikeTarget(Coord3D *retPos, Real weaponRadius, const SpecialPowerTemplate *power)
{
	// GeneralsX @feature Codex 21/12/2026 Differentiate destructive powers from reconnaissance.
	const auto type = power->getSpecialPowerType();
	const Bool smart = TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES);
	const Bool destructive = smart && (type == SPECIAL_SCUD_STORM || type == SPECIAL_NEUTRON_MISSILE ||
		type == NUKE_SPECIAL_NEUTRON_MISSILE || type == SPECIAL_PARTICLE_UPLINK_CANNON ||
		type == SUPW_SPECIAL_PARTICLE_UPLINK_CANNON || type == LAZR_SPECIAL_PARTICLE_UPLINK_CANNON ||
		type == SPECIAL_ARTILLERY_BARRAGE || type == SPECIAL_CARPET_BOMB || type == AIRF_SPECIAL_CARPET_BOMB ||
		type == SPECIAL_CHINA_CARPET_BOMB || type == EARLY_SPECIAL_CHINA_CARPET_BOMB ||
		type == SPECIAL_A10_THUNDERBOLT_STRIKE || type == AIRF_SPECIAL_A10_THUNDERBOLT_STRIKE ||
		type == SPECIAL_DAISY_CUTTER || type == AIRF_SPECIAL_DAISY_CUTTER || type == SPECIAL_ANTHRAX_BOMB ||
		type == SPECIAL_SPECTRE_GUNSHIP || type == AIRF_SPECIAL_SPECTRE_GUNSHIP ||
		type == SUPR_SPECIAL_CRUISE_MISSILE || type == SUPW_SPECIAL_NEUTRON_MISSILE ||
		type == SPECIAL_NAPALM_STRIKE);
	const Bool slow = destructive && (type == SPECIAL_SCUD_STORM || type == SPECIAL_NEUTRON_MISSILE ||
		type == NUKE_SPECIAL_NEUTRON_MISSILE || type == SUPW_SPECIAL_NEUTRON_MISSILE ||
		type == SPECIAL_ARTILLERY_BARRAGE || type == SPECIAL_DAISY_CUTTER || type == AIRF_SPECIAL_DAISY_CUTTER);
	struct Asset
	{
		Coord3D pos;
		Real value;
	};
	std::vector<Asset> assets;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || o->isContained() || m_player->getRelationship(o->getTeam()) != ENEMIES ||
		    !(o->isKindOf(KINDOF_STRUCTURE) || o->isKindOf(KINDOF_INFANTRY) || o->isKindOf(KINDOF_VEHICLE) ||
		      o->isKindOf(KINDOF_AIRCRAFT)) ||
		    (o->isKindOf(KINDOF_AIRCRAFT) && o->isSignificantlyAboveTerrain()) ||
		    (isMaverickAI() && !maverickKnowsAbout(o, m_player->getPlayerIndex())) ||
		    TheGameLogic->isNoRushProtected(o, m_player))
			continue;
		Real value = o->getTemplate()->calcCostToBuild(o->getControllingPlayer());
		// Superweapons cannot destroy command centers or other superweapons.
		if (o->isKindOf(KINDOF_COMMANDCENTER) || o->isKindOf(KINDOF_FS_SUPERWEAPON))
			value /= 10;
		if (destructive)
		{
			if (o->isKindOf(KINDOF_FS_SUPPLY_CENTER) && !hasSuppliesNearby(o)) value *= 0.15f;
			if (o->isKindOf(KINDOF_FS_AIRFIELD) || o->isKindOf(KINDOF_FS_WARFACTORY)) value *= 1.35f;
			if (!o->isKindOf(KINDOF_STRUCTURE) && slow && o->getAI() && o->getAI()->isMoving()) value *= 0.20f;
			if (const BodyModuleInterface *body = o->getBodyModule())
				if (body->getMaxHealth() > 0) value *= max(0.15f, body->getHealth() / body->getMaxHealth());
		}
		if (value > 0)
			assets.push_back({*o->getPosition(), value});
	}

	std::vector<Asset> friendlies;
	if (destructive)
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (!o->isEffectivelyDead() && !o->isContained() && m_player->getRelationship(o->getTeam()) == ALLIES &&
			    (o->isKindOf(KINDOF_STRUCTURE) || o->isKindOf(KINDOF_VEHICLE) || o->isKindOf(KINDOF_INFANTRY)) &&
			    !o->isSignificantlyAboveTerrain())
				friendlies.push_back({*o->getPosition(), Real(o->getTemplate()->calcCostToBuild(o->getControllingPlayer()))});
	const Real radius = max(weaponRadius, 4 * PATHFIND_CELL_SIZE_F);
	auto damage = [&](const Coord3D &center) {
		Real total = 0;
		for (const Asset &asset : assets)
		{
			const Real distance = wingDist(asset.pos, center);
			if (distance < sqr(radius))
				total += asset.value * (1.0f - WWMath::Sqrtf(distance) / (2 * radius));
		}
		if (destructive)
		{
			for (const Asset &asset : friendlies)
				if (wingDist(asset.pos, center) < sqr(radius)) total -= asset.value * 1.5f;
			const UnsignedInt now = TheGameLogic->getFrame();
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				const Player *ally = ThePlayerList->getNthPlayer(i);
				if (!ally || (ally != m_player && m_player->getRelationship(ally->getDefaultTeam()) != ALLIES)) continue;
				const AIPlayer *controller = ally->getComputerController();
				if (controller && controller->m_massStrikeFrame && now - controller->m_massStrikeFrame < 18 * LOGICFRAMES_PER_SECOND &&
				    wingDist(center, controller->m_massStrikePos) < sqr(max(radius, controller->m_massStrikeRadius)))
					total *= 0.20f;
			}
		}
		return total;
	};
	Real best = 0;
	Coord3D target = {};
	for (const Asset &asset : assets)
	{
		const Real value = damage(asset.pos);
		if (value > best)
		{
			best = value;
			target = asset.pos;
		}
	}
	if (best <= (destructive ? 750.0f : 0.0f))
		return FALSE;

	Coord3D center = {};
	Real weight = 0;
	for (const Asset &asset : assets)
	{
		if (wingDist(asset.pos, target) < sqr(radius))
		{
			center.x += asset.pos.x * asset.value;
			center.y += asset.pos.y * asset.value;
			weight += asset.value;
		}
	}
	center.x /= weight;
	center.y /= weight;
	if (damage(center) > best)
		target = center;
	target.z = TheTerrainLogic->getGroundHeight(target.x, target.y);
	if (destructive)
	{
		m_massStrikePos = target;
		m_massStrikeFrame = TheGameLogic->getFrame();
		m_massStrikeRadius = radius;
	}
	*retPos = target;
	return TRUE;
}
