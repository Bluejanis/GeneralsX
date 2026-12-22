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

// AIPlayerUnitTraits.cpp //////////////////////////////////////////////////////////////////////
// What the AI knows about units, templates and the match phase; shared by the AIPlayer files.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"

using namespace MaverickAI;

// GeneralsX @bugfix Codex 21/12/2026 Keep capture assignments across approach, turning and preparation.
ObjectID MaverickAI::activeCaptureTarget(const Object *unit)
{
	if (!unit) return INVALID_ID;
	const auto *ability = unit->findSpecialAbilityUpdate(SPECIAL_INFANTRY_CAPTURE_BUILDING);
	return ability ? ability->getActiveTargetID() : INVALID_ID;
}

Bool MaverickAI::captureTargetClaimed(const Object *target, const Object *except, const Player *player)
{
	if (!target) return FALSE;
	for (Object *unit = TheGameLogic->getFirstObject(); unit; unit = unit->getNextObject())
		if (unit != except && unit->getControllingPlayer() == player && !unit->isEffectivelyDead() &&
		    activeCaptureTarget(unit) == target->getID())
			return TRUE;
	return FALSE;
}


Real MaverickAI::wingDist(const Coord3D &a, const Coord3D &b)
{
	return sqr(a.x-b.x) + sqr(a.y-b.y);
}
Bool MaverickAI::wingAA(const Object *unit)
{
	const auto name = unit->getTemplate()->getName();
	return strstr(name.str(), "QuadCannon") || strstr(name.str(), "TankGattling") || strstr(name.str(), "GattlingTank");
}
// GeneralsX @bugfix Bluejanis 18/12/2026 A Stinger Site's soldiers belong to their site and walk back to it:
// orders for raids or tunnels only send them out and back again.
Bool MaverickAI::maverickIsBound(Object *unit)
{
	for (BehaviorModule **module = unit->getBehaviorModules(); *module; ++module)
		if (SlavedUpdateInterface *slaved = (*module)->getSlavedUpdateInterface())
			return slaved->getSlaverID() != INVALID_ID;
	return FALSE;
}
// A unit of the field army whose only job is shooting at aircraft: no dozers, drones or a Stinger Site's soldiers.
Bool MaverickAI::maverickIsMobileAA(Object *unit)
{
	return unit && unit->isKindOf(KINDOF_CAN_ATTACK) && !unit->isKindOf(KINDOF_STRUCTURE) && !unit->isKindOf(KINDOF_AIRCRAFT) &&
	    !unit->isKindOf(KINDOF_DOZER) && !unit->isKindOf(KINDOF_HARVESTER) && !unit->isKindOf(KINDOF_DRONE) &&
	    !unit->isKindOf(KINDOF_PROJECTILE) && maverickIsPureAASupport(unit) && !maverickIsBound(unit);
}
// GeneralsX @tweak ClaudeCode 20/12/2026 Janis: the Air Force wing values what slows the enemy most: a war
// factory it can nearly destroy is worth a Raptor, two jets on a power plant are worth it when the way is safe,
// and the advanced buildings and supply Chinooks are better targets than another tank.
Int MaverickAI::wingWorth(const Object *target)
{
	if (strstr(target->getTemplate()->getName().str(), "Chinook"))
		return 160;
	if (!target->isKindOf(KINDOF_STRUCTURE) || target->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return 0;
	return target->isKindOf(KINDOF_FS_WARFACTORY) ? 230 : target->isKindOf(KINDOF_FS_ADVANCED_TECH) ? 180 :
	       target->isKindOf(KINDOF_FS_POWER) ? 170 : target->isKindOf(KINDOF_FS_SUPPLY_CENTER) ? 150 :
	       target->isKindOf(KINDOF_FS_AIRFIELD) ? 140 : target->isKindOf(KINDOF_FS_BARRACKS) ? 120 : 0;
}

// Enough jets to take this share of what is left of the target, by the damage one full load does to it.
Int MaverickAI::wingJetsFor(Object *jet, const Object *target, Int fewest, Real share)
{
	Weapon *missiles = jet->getCurrentWeapon();
	const BodyModuleInterface *body = target->getBodyModule();
	const Real load = missiles ? missiles->estimateWeaponDamage(jet, target) * max(1, missiles->getClipSize()) : 0.0f;
	return load > 0.0f && body ? max(fewest, (Int)ceilf(share * body->getHealth() / load)) : 99;
}

// The gathered jets left over from a War Factory strike take a second War Factory at the same moment.
void MaverickAI::wingSecondFactory(Player *player, Object **jets, Int count, Object *const *factories, const Int *need, const Real *score,
                                   Int factoryCount, const Object *first)
{
	Int best = -1;
	for (Int k = 0; k < factoryCount; ++k)
		if (factories[k] != first && need[k] <= count && (best < 0 || score[k] > score[best]))
			best = k;
	if (best < 0)
		return;
	Object *target = factories[best];
	for (Int i = 0; i < need[best]; ++i)
	{
		Int pick = i;
		for (Int j = i + 1; j < count; ++j)
			if (wingDist(*jets[j]->getPosition(), *target->getPosition()) < wingDist(*jets[pick]->getPosition(), *target->getPosition()))
				pick = j;
		Object *jet = jets[pick];
		jets[pick] = jets[i];
		jets[i] = jet;
		jet->getAI()->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	}
	if (TheGlobalData->m_aiTrace)
		printf("GX_ORDER %u %d %d %s %d %d %.0f %.0f\n", TheGameLogic->getFrame(), player->getPlayerIndex(), int(target->getID()),
		       target->getTemplate()->getName().str(), need[best], 0, target->getPosition()->x, target->getPosition()->y);
}

// GeneralsX @tweak ClaudeCode 20/12/2026 Janis: an anti-air gun our ground army, or an ally's, is already fighting
// does not keep the wing at home ('busy'), and those armies away from home ('front') let a few ready jets join
// their attack on a building instead of waiting for a full raid.
void MaverickAI::wingFronts(Player *player, const Coord3D &home, Object *const *aa, Int guns, Bool *busy, Coord3D *front, Int *fronts)
{
	Int around[64] = {};
	for (Object *ally = TheGameLogic->getFirstObject(); ally; ally = ally->getNextObject())
	{
		if (ally->isEffectivelyDead() || ally->isContained() || ally->isKindOf(KINDOF_STRUCTURE) || ally->isKindOf(KINDOF_AIRCRAFT) ||
		    ally->isKindOf(KINDOF_DOZER) || ally->isKindOf(KINDOF_HARVESTER) || !ally->isKindOf(KINDOF_CAN_ATTACK) ||
		    (ally->getControllingPlayer() != player && player->getRelationship(ally->getTeam()) != ALLIES))
			continue;
		for (Int i = 0; i < guns; ++i)
			if (wingDist(*ally->getPosition(), *aa[i]->getPosition()) < sqr(300.0f))
				++around[i];
		if (*fronts < 128 && wingDist(*ally->getPosition(), home) > sqr(1200.0f))
			front[(*fronts)++] = *ally->getPosition();
	}
	for (Int i = 0; i < guns; ++i)
		busy[i] = around[i] >= 3;
}

Bool MaverickAI::wingFinished(const Object *obj)
{
	return obj && !obj->isEffectivelyDead() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
		!obj->testStatus(OBJECT_STATUS_SOLD);
}

//-------------------------------------------------------------------------------------------------
Int MaverickAI::openingStyle(const Player *player)
{
	const UnsignedInt seed = TheGameInfo ? TheGameInfo->getSeed() : 0;
	return ((seed ^ (seed >> 16)) + 7u * player->getPlayerIndex()) % 3u;
}

Bool MaverickAI::rushIsStalled(Player *player)
{
	const auto *logic = TheGameLogic;
	if (!logic->usesTeamStrategy() || logic->getNoRushMinutes() != 0 ||
		TheGameLogic->getFrame() < 90u * LOGICFRAMES_PER_SECOND)
		return FALSE;
	ScoreKeeper *score = player->getScoreKeeper();
	return score->getTotalUnitsLost() >= 4 + score->getTotalUnitsDestroyed() &&
		score->getTotalBuildingsDestroyed() == 0;
}

UnsignedInt MaverickAI::mobilizationFrames()
{
	const UnsignedInt duration = TheGameLogic->getNoRushEndFrame();
	return min(180u * LOGICFRAMES_PER_SECOND, duration * 3u / 10u);
}

Bool MaverickAI::preparingArmy()
{
	return TheGameLogic->usesTeamStrategy() && TheGameLogic->isNoRushActive() &&
		TheGameLogic->getFrame() + mobilizationFrames() >= TheGameLogic->getNoRushEndFrame();
}

// GeneralsX @feature fbraz3 01/12/2026 Fog-of-War reactive team scoring helpers for Maverick AI (Ciclo 2)

Bool MaverickAI::maverickTemplateHasModule( const ThingTemplate *tmpl, const char *moduleName )
{
	if( tmpl == nullptr || moduleName == nullptr )
		return FALSE;
	const ModuleInfo &modInfo = tmpl->getBehaviorModuleInfo();
	for( Int i = 0; i < modInfo.getCount(); ++i )
	{
		if( modInfo.getNthName( i ) == moduleName )
			return TRUE;
	}
	return FALSE;
}

Bool MaverickAI::maverickTemplateHasContain( const ThingTemplate *tmpl )
{
	if( tmpl == nullptr )
		return FALSE;
	const ModuleInfo &modInfo = tmpl->getBehaviorModuleInfo();
	for( Int i = 0; i < modInfo.getCount(); ++i )
	{
		if( strstr( modInfo.getNthName( i ).str(), "Contain" ) != nullptr )
			return TRUE;
	}
	return FALSE;
}

Bool MaverickAI::maverickTemplateCanAttackAir( const ThingTemplate *tmpl )
{
	if( tmpl == nullptr )
		return FALSE;
	const WeaponTemplateSetVector &sets = tmpl->getWeaponTemplateSets();
	for( size_t s = 0; s < sets.size(); ++s )
	{
		for( Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot )
		{
			const WeaponTemplate *wt = sets[s].getNth( (WeaponSlotType)slot );
			if( wt && (wt->getAntiMask() & WEAPON_ANTI_AIRBORNE_VEHICLE) != 0 )
				return TRUE;
		}
	}
	return FALSE;
}

// Every anti-air weapon fires missiles that a point-defense laser can shoot down (Stinger, Patriot, rocket soldiers).
Bool MaverickAI::maverickTemplateMissileAA( const ThingTemplate *tmpl )
{
	if( tmpl == nullptr )
		return FALSE;
	Bool any = FALSE;
	const WeaponTemplateSetVector &sets = tmpl->getWeaponTemplateSets();
	for( size_t s = 0; s < sets.size(); ++s )
	{
		for( Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot )
		{
			const WeaponTemplate *wt = sets[s].getNth( (WeaponSlotType)slot );
			if( wt == nullptr || (wt->getAntiMask() & WEAPON_ANTI_AIRBORNE_VEHICLE) == 0 )
				continue;
			const ThingTemplate *missile = wt->getProjectileTemplate();
			if( missile == nullptr || !(missile->isKindOf( KINDOF_SMALL_MISSILE ) || missile->isKindOf( KINDOF_BALLISTIC_MISSILE )) )
				return FALSE;
			any = TRUE;
		}
	}
	return any;
}

Bool MaverickAI::maverickTemplatePreferredAgainst( const ThingTemplate *tmpl, KindOfType kind )
{
	if( tmpl == nullptr )
		return FALSE;
	const WeaponTemplateSetVector &sets = tmpl->getWeaponTemplateSets();
	for( size_t s = 0; s < sets.size(); ++s )
	{
		for( Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot )
		{
			if( sets[s].getNthPreferredAgainstMask( (WeaponSlotType)slot ).test( kind ) )
				return TRUE;
		}
	}
	return FALSE;
}

// GeneralsX @feature fbraz3 02/12/2026 Query max unmodified weapon range of a ThingTemplate for siege scoring/injection
Real MaverickAI::maverickTemplateMaxWeaponRange( const ThingTemplate *tmpl )
{
	if( tmpl == nullptr )
		return 0.0f;
	Real maxRange = 0.0f;
	const WeaponTemplateSetVector &sets = tmpl->getWeaponTemplateSets();
	for( size_t s = 0; s < sets.size(); ++s )
	{
		for( Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot )
		{
			const WeaponTemplate *wt = sets[s].getNth( (WeaponSlotType)slot );
			if( wt )
			{
				const Real r = wt->getUnmodifiedAttackRange();
				if( r > maxRange )
					maxRange = r;
			}
		}
	}
	return maxRange;
}

Bool MaverickAI::isRadarVan(const ThingTemplate *unit)
{
	return unit->isKindOf(KINDOF_VEHICLE) && strstr(unit->getName().str(), "RadarVan") != nullptr;
}

//----------------------------------------------------------------------------------------------------------
// GeneralsX @feature fbraz3 27/11/2026 Fair scouting and adaptive economy for Maverick Army AI (Phase 2)
Bool MaverickAI::maverickStartPositionLoc( Int startNdx, Coord3D *pos )
{
	if( startNdx < 0 || startNdx >= MAX_PLAYER_COUNT || TheTerrainLogic == nullptr )
		return FALSE;

	AsciiString name;
	name.format( "Player_%d_Start", startNdx + 1 );
	Waypoint *way = TheTerrainLogic->getWaypointByName( name );
	if( way == nullptr )
		return FALSE;

	*pos = *way->getLocation();
	return TRUE;
}

// GeneralsX @feature fbraz3 01/12/2026 Mod-safe healing and propaganda support helpers for Maverick AI
Bool MaverickAI::maverickHasPropagandaBehavior( const Object *obj )
{
	if( obj == nullptr )
		return FALSE;
	if( obj->isDisabled() )
	{
		DisabledMaskType allButHeld = MAKE_DISABLED_MASK( DISABLED_HELD );
		FLIP_DISABLEDMASK( allButHeld );
		if( TEST_DISABLEDMASK_ANY( obj->getDisabledFlags(), allButHeld ) )
			return FALSE;
	}
	static const NameKeyType key_PropagandaTowerBehavior = NAMEKEY( "PropagandaTowerBehavior" );
	return obj->findUpdateModule( key_PropagandaTowerBehavior ) != nullptr;
}

Bool MaverickAI::maverickIsMobileHealer( const Object *obj )
{
	if( obj == nullptr || obj->isKindOf( KINDOF_STRUCTURE ) || obj->isKindOf( KINDOF_CAN_ATTACK ) )
		return FALSE;
	static const NameKeyType key_AutoHealBehavior = NAMEKEY( "AutoHealBehavior" );
	const AutoHealBehavior *ahb = (const AutoHealBehavior *)obj->findUpdateModule( key_AutoHealBehavior );
	if( ahb == nullptr || !ahb->isHealActive() )
		return FALSE;
	const AutoHealBehaviorModuleData *d = ahb->getHealModuleData();
	return d != nullptr && d->m_radius > 0.0f;
}

Bool MaverickAI::maverickCanAutoHealUnit( const Object *healer, const Object *unit )
{
	if( healer == nullptr || unit == nullptr )
		return FALSE;
	static const NameKeyType key_AutoHealBehavior = NAMEKEY( "AutoHealBehavior" );
	const AutoHealBehavior *ahb = (const AutoHealBehavior *)healer->findUpdateModule( key_AutoHealBehavior );
	if( ahb == nullptr || !ahb->isHealActive() )
		return FALSE;
	const AutoHealBehaviorModuleData *d = ahb->getHealModuleData();
	if( d == nullptr || d->m_radius <= 0.0f )
		return FALSE;
	if( d->m_skipSelfForHealing && healer == unit )
		return FALSE;
	return unit->isAnyKindOf( d->m_kindOf ) && !unit->isAnyKindOf( d->m_forbiddenKindOf );
}

Bool MaverickAI::maverickTemplateHasPropagandaBehavior( const ThingTemplate *tmpl )
{
	return maverickTemplateHasModule( tmpl, "PropagandaTowerBehavior" );
}

Bool MaverickAI::maverickIsSafeHub( const Object *hub, const AIInfluenceMap &influence )
{
	if( hub == nullptr || hub->isEffectivelyDead() )
		return FALSE;
	if( hub->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || hub->testStatus( OBJECT_STATUS_SOLD ) )
		return FALSE;
	const Coord3D *pos = hub->getPosition();
	return influence.enemyAt( pos->x, pos->y ) <= influence.friendAt( pos->x, pos->y );
}

//----------------------------------------------------------------------------------------------------------
// GeneralsX @feature fbraz3 27/11/2026 Phase 3 tactical micro, influence map, retreats, capture & hijack (from CnCGeneralsZH-Reforged)
Bool MaverickAI::maverickKnowsAbout( const Object *obj, Int observerNdx )
{
	if( obj == nullptr )
		return FALSE;
	if( observerNdx < 0 )
		return TRUE;
	const ObjectShroudStatus shroud = obj->getShroudedStatus( observerNdx );
	if( obj->isKindOf( KINDOF_STRUCTURE ) )
	{
		if( shroud == OBJECTSHROUD_SHROUDED )
			return FALSE;
	}
	else
	{
		if( shroud > OBJECTSHROUD_PARTIAL_CLEAR )
			return FALSE;
	}
	if( !obj->testStatus( OBJECT_STATUS_STEALTHED ) || obj->testStatus( OBJECT_STATUS_DETECTED ) )
		return TRUE;
	const Player *observer = ThePlayerList ? ThePlayerList->getNthPlayer( observerNdx ) : nullptr;
	return observer != nullptr && observer->getRelationship( obj->getTeam() ) == ALLIES;
}

Real MaverickAI::maverickCombatPower( const Object *obj )
{
	if( obj == nullptr || !obj->isKindOf( KINDOF_CAN_ATTACK ) )
		return 0.0f;
	if( obj->isKindOf( KINDOF_DOZER ) || obj->isKindOf( KINDOF_HARVESTER ) )
		return 0.0f;
	const Int cost = obj->getTemplate()->friend_getBuildCost();
	return (cost > 0) ? (Real)cost : 100.0f;
}

Real MaverickAI::maverickAttackRange( const Object *obj )
{
	if( obj == nullptr )
		return 0.0f;
	const Weapon *w = obj->getCurrentWeapon();
	if( w == nullptr )
		return 0.0f;
	return w->getAttackRange( obj );
}

// GeneralsX @feature ClaudeCode 18/12/2026 How far the gun a unit fires on its own reaches the ground. A Patriot
// Battery's linked secondary (450) only fires while another Patriot does, so reading the current weapon
// made artillery (300-350) think it never outranged one. Found by Zero Hour Reforged.
Real MaverickAI::maverickGroundReach( const Object *obj )
{
	const Weapon *w = obj ? obj->getWeaponInWeaponSlot( PRIMARY_WEAPON ) : nullptr;
	if( w && (w->getAntiMask() & WEAPON_ANTI_GROUND) )
		return w->getAttackRange( obj );
	return maverickAttackRange( obj );
}

// GeneralsX @feature fbraz3 01/12/2026 Influence-gradient kiting step and high-value target scoring for Maverick AI
Bool MaverickAI::maverickFindBestSafeStep( const AIInfluenceMap &inf, const Coord3D &pos, const Coord3D &baseCenter, Real stepDist, Coord3D &outPos )
{
	static const Real kDirs[8][2] = {
		{  1.0f,  0.0f }, { -1.0f,  0.0f }, {  0.0f,  1.0f }, {  0.0f, -1.0f },
		{  0.70710678f,  0.70710678f }, { -0.70710678f,  0.70710678f },
		{  0.70710678f, -0.70710678f }, { -0.70710678f, -0.70710678f }
	};
	const Real curEnemy = inf.enemyAt( pos.x, pos.y );
	const Real curNet = inf.friendAt( pos.x, pos.y ) - curEnemy;
	Bool found = FALSE;
	Real bestEnemy = curEnemy;
	Real bestNet = curNet;
	Real bestBaseDistSqr = 0.0f;

	for( Int i = 0; i < 8; ++i )
	{
		Coord3D cand;
		cand.x = pos.x + kDirs[i][0] * stepDist;
		cand.y = pos.y + kDirs[i][1] * stepDist;
		cand.z = TheTerrainLogic->getGroundHeight( cand.x, cand.y );
		const Real candEnemy = inf.enemyAt( cand.x, cand.y );
		const Real candNet = inf.friendAt( cand.x, cand.y ) - candEnemy;
		if( candEnemy >= curEnemy && candNet <= curNet + 10.0f )
			continue;

		const Real baseDistSqr = sqr( cand.x - baseCenter.x ) + sqr( cand.y - baseCenter.y );
		if( !found || candNet > bestNet + 1.0f || (WWMath::Fabs( candNet - bestNet ) <= 1.0f && (candEnemy < bestEnemy || baseDistSqr < bestBaseDistSqr)) )
		{
			found = TRUE;
			bestEnemy = candEnemy;
			bestNet = candNet;
			bestBaseDistSqr = baseDistSqr;
			outPos = cand;
		}
	}
	return found;
}

Real MaverickAI::maverickScoreTarget( const Object *attacker, const Object *enemy )
{
	if( attacker == nullptr || enemy == nullptr )
		return -10000.0f;

	Real score = 0.0f;
	if( maverickIsMobileHealer( enemy ) )
		score += 400.0f;

	const ContainModuleInterface *contain = enemy->getContain();
	if( contain != nullptr && contain->isPassengerAllowedToFire() && contain->getContainCount() > 0 )
		score += 320.0f;

	if( enemy->isKindOf( KINDOF_DOZER ) || enemy->isKindOf( KINDOF_HARVESTER ) )
		score += 260.0f;

	const BodyModuleInterface *body = enemy->getBodyModule();
	if( body != nullptr && body->getMaxHealth() > 0.0f )
	{
		const Real hpRatio = WWMath::Div_Safe( body->getHealth(), body->getMaxHealth(), 1.0f );
		if( hpRatio < 0.35f )
			score += 220.0f;
	}

	static const NameKeyType key_StealthDetectorUpdate = NAMEKEY( "StealthDetectorUpdate" );
	if( !enemy->isKindOf( KINDOF_STRUCTURE ) && enemy->findUpdateModule( key_StealthDetectorUpdate ) != nullptr )
		score += 180.0f;

	const Coord3D *aPos = attacker->getPosition();
	const Coord3D *ePos = enemy->getPosition();
	const Real dist = WWMath::Sqrtf( sqr( aPos->x - ePos->x ) + sqr( aPos->y - ePos->y ) );
	score -= dist * 0.1f;
	return score;
}

// GeneralsX @feature Bluejanis 18/12/2026 What an enemy structure is worth to a siege: income first, then
// the tech that powers up the army (Propaganda Center, Strategy Center), then production. Power plants
// before barracks, and before everything but income while they keep base defenses running.
Int MaverickAI::maverickSiegeValue( const Object *structure, Bool poweredDefenses )
{
	const char *name = structure->getTemplate()->getName().str();
	if( structure->isKindOf( KINDOF_CASH_GENERATOR ) || structure->isKindOf( KINDOF_FS_SUPPLY_CENTER ) ||
		structure->isKindOf( KINDOF_FS_SUPPLY_DROPZONE ) || structure->isKindOf( KINDOF_FS_BLACK_MARKET ) || strstr( name, "InternetCenter" ) )
		return 100;
	if( strstr( name, "PropagandaCenter" ) || strstr( name, "StrategyCenter" ) )
		return 90;
	if( structure->isKindOf( KINDOF_FS_WARFACTORY ) || structure->isKindOf( KINDOF_FS_AIRFIELD ) )
		return 80;
	if( structure->isKindOf( KINDOF_FS_POWER ) )
		return poweredDefenses ? 95 : 60;
	if( structure->isKindOf( KINDOF_FS_BARRACKS ) )
		return 55;
	if( structure->isKindOf( KINDOF_COMMANDCENTER ) )
		return 20;
	return 30;
}

Bool MaverickAI::maverickIsPureAASupport( const Object *unit )
{
	if( unit == nullptr || !unit->isKindOf( KINDOF_CAN_ATTACK ) )
		return TRUE;
	const ThingTemplate *t = unit->getTemplate();
	return maverickTemplateCanAttackAir( t ) &&
		!maverickTemplatePreferredAgainst( t, KINDOF_VEHICLE ) &&
		!maverickTemplatePreferredAgainst( t, KINDOF_INFANTRY );
}

Bool MaverickAI::maverickInTeamArray( const Team *team, const Team *const *arr, Int count )
{
	for( Int i = 0; i < count; ++i )
	{
		if( arr[ i ] == team )
			return TRUE;
	}
	return FALSE;
}

// GeneralsX @feature fbraz3 02/12/2026 Combined-arms role helpers: heavy frontline screens protecting long-range siege/artillery
Bool MaverickAI::maverickIsLongRangeSiege( const Object *unit )
{
	if( unit == nullptr || unit->isKindOf( KINDOF_STRUCTURE ) || unit->isKindOf( KINDOF_AIRCRAFT ) )
		return FALSE;
	return maverickAttackRange( unit ) >= 300.0f;
}

Bool MaverickAI::maverickIsHeavyFrontliner( const Object *unit )
{
	if( unit == nullptr || !unit->isKindOf( KINDOF_VEHICLE ) || !unit->isKindOf( KINDOF_CAN_ATTACK ) ||
		unit->isKindOf( KINDOF_AIRCRAFT ) || unit->isKindOf( KINDOF_DOZER ) || unit->isKindOf( KINDOF_HARVESTER ) )
		return FALSE;
	if( maverickIsPureAASupport( unit ) || maverickAttackRange( unit ) >= 300.0f )
		return FALSE;
	const BodyModuleInterface *body = unit->getBodyModule();
	return body != nullptr && body->getMaxHealth() >= 300.0f;
}

Coord3D MaverickAI::maverickComputeOffsetToward( const Coord3D &from, const Coord3D &toward, Real dist )
{
	const Real dx = toward.x - from.x;
	const Real dy = toward.y - from.y;
	const Real len = WWMath::Sqrtf( dx * dx + dy * dy );
	if( len <= 1.0f )
		return from;
	const Real step = min<Real>( dist, len * 0.8f );
	Coord3D res;
	res.x = from.x + WWMath::Div_Safe( dx, len, 0.0f ) * step;
	res.y = from.y + WWMath::Div_Safe( dy, len, 0.0f ) * step;
	res.z = TheTerrainLogic->getGroundHeight( res.x, res.y );
	return res;
}

void MaverickAI::maverickBuildCombatAllies( const Player *player, std::vector<MaverickCombatAllyInfo> &out )
{
	out.clear();
	for( Object *ally = TheGameLogic->getFirstObject(); ally; ally = ally->getNextObject() )
	{
		if( ally->isEffectivelyDead() || ally->isContained() || ally->getControllingPlayer() != player )
			continue;
		if( ally->isKindOf( KINDOF_STRUCTURE ) || ally->isKindOf( KINDOF_AIRCRAFT ) || ally->isKindOf( KINDOF_DOZER ) || ally->isKindOf( KINDOF_HARVESTER ) )
			continue;
		if( maverickIsPureAASupport( ally ) )
			continue;
		MaverickCombatAllyInfo info;
		info.obj = ally;
		info.x = ally->getPosition()->x;
		info.y = ally->getPosition()->y;
		info.canAttack = ally->isKindOf( KINDOF_CAN_ATTACK );
		info.neighbors350 = 0;
		info.neighbors450 = 0;
		out.push_back( info );
	}
	const size_t n = out.size();
	for( size_t i = 0; i < n; ++i )
	{
		for( size_t j = i + 1; j < n; ++j )
		{
			const Real dx = out[ i ].x - out[ j ].x;
			const Real dy = out[ i ].y - out[ j ].y;
			const Real dSqr = dx * dx + dy * dy;
			if( dSqr <= sqr( 450.0f ) )
			{
				++out[ i ].neighbors450;
				++out[ j ].neighbors450;
				if( dSqr <= sqr( 350.0f ) )
				{
					++out[ i ].neighbors350;
					++out[ j ].neighbors350;
				}
			}
		}
	}
}


// GeneralsX @feature Codex 20/12/2026 Compare surviving combat strength, not original squad sizes.
// Cost is a coarse strength estimate, scaled by remaining health; exclude pure anti-air units.
void MaverickAI::localGroundPower(const Player *player, const Coord3D &pos, Real range, Real *friendly, Real *enemy)
{
	*friendly = *enemy = 0.0f;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || o->isContained() || o->isKindOf(KINDOF_AIRCRAFT) ||
		    o->isKindOf(KINDOF_PROJECTILE) || !o->isKindOf(KINDOF_CAN_ATTACK) ||
		    wingDist(*o->getPosition(), pos) > sqr(range) || maverickGroundReach(o) <= 0.0f)
			continue;
		const Player *owner = o->getControllingPlayer();
		const Bool ownSide = owner == player || player->getRelationship(o->getTeam()) == ALLIES;
		if (!owner || (!ownSide && (player->getRelationship(o->getTeam()) != ENEMIES ||
		    !maverickKnowsAbout(o, player->getPlayerIndex()))))
			continue;
		const BodyModuleInterface *body = o->getBodyModule();
		const Real hp = body && body->getMaxHealth() > 0.0f ?
		    max(0.0f, min(1.0f, WWMath::Div_Safe(body->getHealth(), body->getMaxHealth(), 0.0f))) : 1.0f;
		const Real value = Real(o->getTemplate()->calcCostToBuild(owner)) * hp;
		if (ownSide)
			*friendly += value;
		else
			*enemy += value;
	}
}
