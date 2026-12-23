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

// AIPlayerRetreats.cpp ////////////////////////////////////////////////////////////////////////
// Retreats, healing, captures and hijacks.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"

using namespace MaverickAI;

namespace
{
// A stealthy Hijacker keeps this far from known stealth detectors.
const Real HIJACK_DETECTOR_GAP = 350.0f;
}


void AIPlayer::doRetreats()
{
	if( m_player == nullptr || !m_player->isPlayableSide() || !m_baseCenterSet )
		return;

	if( --m_retreatTimer > 0 )
		return;
	m_retreatTimer = 2 * LOGICFRAMES_PER_SECOND;

	if( !m_influence.isBuilt() )
		rebuildInfluence();

	const Real homeRadiusSqr = sqr( m_baseRadius * 1.3f );
	const Bool baseUnderAttack = m_influence.enemyAt( m_baseCenter.x, m_baseCenter.y ) > m_influence.friendAt( m_baseCenter.x, m_baseCenter.y ) * 0.5f;

	// GeneralsX @feature fbraz3 01/12/2026 Garrison empty defensive bunkers/firebases near base
	for( Object *emptyGarrison = TheGameLogic->getFirstObject(); emptyGarrison; emptyGarrison = emptyGarrison->getNextObject() )
	{
		// GeneralsX @feature Codex 21/12/2026 Occupy useful neutral garrisons rather than destroy them.
		const Bool neutral = TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES) &&
		    emptyGarrison->getControllingPlayer() != m_player &&
		    m_player->getRelationship(emptyGarrison->getTeam()) == NEUTRAL;
		if( emptyGarrison->isEffectivelyDead() || (emptyGarrison->getControllingPlayer() != m_player && !neutral) )
			continue;
		if( !emptyGarrison->isKindOf( KINDOF_STRUCTURE ) || emptyGarrison->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || emptyGarrison->testStatus( OBJECT_STATUS_SOLD ) )
			continue;
		ContainModuleInterface *contain = emptyGarrison->getContain();
		const Bool rockets = TheGameLogic->usesWingFormation() && m_wingRole == WingFlank &&
		    strstr(emptyGarrison->getTemplate()->getName().str(), "ChinaBunker");
		if( contain == nullptr || contain->isTunnelContain() || contain->getContainMax() <= 0 ||
		    contain->getContainCount() >= (rockets ? min(3, Int(contain->getContainMax())) : 1) )
			continue;
		if (neutral)
		{
			if (!contain->isGarrisonable() || !maverickKnowsAbout(emptyGarrison, m_player->getPlayerIndex())) continue;
			Real ours, theirs;
			localGroundPower(m_player, *emptyGarrison->getPosition(), 500.0f, &ours, &theirs);
			if (ours < max(500.0f, theirs) || (m_wingRole != WingFlank && wingDist(*emptyGarrison->getPosition(), m_baseCenter) > sqr(1200.0f))) continue;
		}
		else if (wingDist(*emptyGarrison->getPosition(), m_baseCenter) > (rockets ? sqr(880.0f) : homeRadiusSqr))
			continue;

		Object *bestInf = nullptr;
		Real bestInfSqr = sqr( rockets ? 820.0f : 450.0f );
		Int availableRockets = 0;
		for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
		{
			if( obj->isEffectivelyDead() || obj->isContained() || obj->getControllingPlayer() != m_player )
				continue;
			if( !obj->isKindOf( KINDOF_INFANTRY ) || obj->isKindOf( KINDOF_DOZER ) )
				continue;
			if( obj->getID() == m_capturerID || obj->getID() == m_hijackerID || obj->getID() == m_scoutID[0] || obj->getID() == m_scoutID[1] )
				continue;
			if (TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES) && (isOilCapturer(obj->getID()) || activeCaptureTarget(obj) != INVALID_ID)) continue;
			if (neutral && (isOilCapturer(obj->getID()) || obj->findSpecialPowerModuleInterface(SPECIAL_BLACKLOTUS_CAPTURE_BUILDING) ||
			    strstr(obj->getTemplate()->getName().str(), "Terrorist"))) continue;
			AIUpdateInterface *infAI = obj->getAI();
			if (rockets)
			{
				if (!strstr(obj->getTemplate()->getName().str(), "InfantryTankHunter"))
					continue;
				++availableRockets;
			}
			if( infAI == nullptr || !infAI->isIdle() || (infAI->getMoodMatrixValue() & MM_Mood_Sleep) != 0 || !contain->isValidContainerFor( obj, TRUE ) )
				continue;
			const Real d = sqr( obj->getPosition()->x - emptyGarrison->getPosition()->x ) + sqr( obj->getPosition()->y - emptyGarrison->getPosition()->y );
			if (neutral)
			{
				Coord3D approach = maverickComputeOffsetToward(*emptyGarrison->getPosition(), *obj->getPosition(), 60.0f);
				if (!TheAI->pathfinder()->clientSafeQuickDoesPathExist(infAI->getLocomotorSet(), obj->getPosition(), &approach)) continue;
			}
			if( d < bestInfSqr )
			{
				bestInf = obj;
				bestInfSqr = d;
			}
		}
		if (rockets && !bestInf && availableRockets < 3 && TheGameLogic->getFrame() >= m_nextBunkerOrder &&
		    m_player->getMoney()->countMoney() >= 1500 && !TheGameLogic->isNoRushEconomyPhase())
		{
			m_nextBunkerOrder = TheGameLogic->getFrame() + 20 * LOGICFRAMES_PER_SECOND;
			queueRushUnit("InfantryTankHunter");
		}
		if( bestInf != nullptr )
		{
			bestInf->getAI()->aiEnter( emptyGarrison, CMD_FROM_AI );
			break;
		}
	}

	// GeneralsX @feature fbraz3 01/12/2026 Mod-safe support-aware retreat routing (Tunnel, Speaker/AutoHeal, War Factory)
	for( Player::PlayerTeamList::const_iterator t = m_player->getPlayerTeams()->begin(); t != m_player->getPlayerTeams()->end(); ++t )
	{
		const TeamTemplateInfo *info = (*t)->getTemplateInfo();
		if( info && (info->m_isBaseDefense || info->m_isPerimeterDefense) )
			continue;

		for( DLINK_ITERATOR<Team> iter = (*t)->iterate_TeamInstanceList(); !iter.done(); iter.advance() )
		{
			Team *team = iter.cur();
			if( team == nullptr )
				continue;

			for( DLINK_ITERATOR<Object> objIter = team->iterate_TeamMemberList(); !objIter.done(); objIter.advance() )
			{
				Object *unit = objIter.cur();
				if( unit == nullptr || unit->isEffectivelyDead() || unit->isContained() )
					continue;
				if( unit->isKindOf( KINDOF_STRUCTURE ) || unit->isKindOf( KINDOF_DOZER ) || unit->isKindOf( KINDOF_HARVESTER ) || unit->isKindOf( KINDOF_AIRCRAFT ) )
					continue;
				if (reservedDemoRaidUnit(unit->getID())) continue;
				if( unit->getID() == m_capturerID || unit->getID() == m_hijackerID )
					continue;
				if (isBlastTank(unit->getID()) || isAmbushTank(unit->getID()))
					continue;
				AIUpdateInterface *ai = unit->getAI();
				BodyModuleInterface *body = unit->getBodyModule();
				if( ai == nullptr || body == nullptr )
					continue;

				const Real maxHp = body->getMaxHealth();
				if( maxHp <= 0.0f )
					continue;
				const Real hpRatio = WWMath::Div_Safe( body->getHealth(), maxHp, 1.0f );
				const Coord3D *pos = unit->getPosition();

				// Heal-hold hysteresis: keep wounded units resting near a safe healing hub until 70% HP
				if( hpRatio < 0.70f && !baseUnderAttack && m_influence.enemyAt( pos->x, pos->y ) <= 0.0f )
				{
					Bool nearSafeHealer = FALSE;
					for( Object *hub = TheGameLogic->getFirstObject(); hub; hub = hub->getNextObject() )
					{
						if( hub == unit || !maverickIsSafeHub( hub, m_influence ) )
							continue;
						const Relationship rel = m_player->getRelationship( hub->getTeam() );
						if( hub->getControllingPlayer() != m_player && rel != ALLIES )
							continue;
						const Real distSqr = sqr( hub->getPosition()->x - pos->x ) + sqr( hub->getPosition()->y - pos->y );
						Bool inHealRange = FALSE;
						if( maverickCanAutoHealUnit( hub, unit ) )
						{
							static const NameKeyType key_AutoHealBehavior = NAMEKEY( "AutoHealBehavior" );
							const AutoHealBehavior *ahb = (const AutoHealBehavior *)hub->findUpdateModule( key_AutoHealBehavior );
							if( ahb && ahb->getHealModuleData() && distSqr <= sqr( ahb->getHealModuleData()->m_radius ) )
								inHealRange = TRUE;
						}
						if( !inHealRange && maverickHasPropagandaBehavior( hub ) )
						{
							static const NameKeyType key_PropagandaTowerBehavior = NAMEKEY( "PropagandaTowerBehavior" );
							const PropagandaTowerBehavior *ptb = (const PropagandaTowerBehavior *)hub->findUpdateModule( key_PropagandaTowerBehavior );
							if( ptb && ptb->getPropagandaModuleData() && distSqr <= sqr( ptb->getPropagandaModuleData()->m_scanRadius ) )
								inHealRange = TRUE;
						}
						if( !inHealRange && (hub->getControllingPlayer() == m_player) && unit->isKindOf( KINDOF_VEHICLE ) &&
							(hub->isKindOf( KINDOF_FS_WARFACTORY ) || hub->isKindOf( KINDOF_REPAIR_PAD )) &&
							distSqr <= sqr( 160.0f ) )
						{
							inHealRange = TRUE;
						}
						if( inHealRange )
						{
							nearSafeHealer = TRUE;
							break;
						}
					}
					if( nearSafeHealer )
					{
						if( ai->isMoving() )
							ai->aiIdle( CMD_FROM_AI );
						continue;
					}
				}

				if( sqr( pos->x - m_baseCenter.x ) + sqr( pos->y - m_baseCenter.y ) <= homeRadiusSqr )
					continue;

				const Bool isVeteran = unit->getVeterancyLevel() >= LEVEL_VETERAN;
				const Bool outnumbered = m_influence.enemyAt( pos->x, pos->y ) > m_influence.friendAt( pos->x, pos->y ) * 1.5f;

				const Bool preserve = TheGameLogic->usesTeamStrategy();
				const Bool valuable = isVeteran || (preserve && unit->getTemplate()->calcCostToBuild(m_player) >= 1200);
				if( (valuable && hpRatio < (preserve ? 0.55f : 0.35f)) || (outnumbered && hpRatio < (preserve ? 0.45f : 0.25f)) )
				{
					m_strategy = "Retreating for repairs";
					Object *bestTunnel = nullptr;
					Real bestTunnelSqr = 0.0f;
					Object *bestHeal = nullptr;
					Real bestHealSqr = 0.0f;
					Object *bestFactory = nullptr;
					Real bestFactorySqr = 0.0f;

					for( Object *hub = TheGameLogic->getFirstObject(); hub; hub = hub->getNextObject() )
					{
						if( hub == unit || !maverickIsSafeHub( hub, m_influence ) )
							continue;
						const Bool mine = (hub->getControllingPlayer() == m_player);
						const Relationship rel = m_player->getRelationship( hub->getTeam() );
						if( !mine && rel != ALLIES )
							continue;

						const Real d = sqr( hub->getPosition()->x - pos->x ) + sqr( hub->getPosition()->y - pos->y );
						if( mine && hub->isKindOf( KINDOF_STRUCTURE ) && hub->getContain() && hub->getContain()->isTunnelContain() &&
							hub->getContain()->isValidContainerFor( unit, TRUE ) )
						{
							if( bestTunnel == nullptr || d < bestTunnelSqr )
							{
								bestTunnel = hub;
								bestTunnelSqr = d;
							}
						}
						else if( maverickHasPropagandaBehavior( hub ) || maverickCanAutoHealUnit( hub, unit ) )
						{
							if( bestHeal == nullptr || d < bestHealSqr )
							{
								bestHeal = hub;
								bestHealSqr = d;
							}
						}
						else if( mine && unit->isKindOf( KINDOF_VEHICLE ) && (hub->isKindOf( KINDOF_FS_WARFACTORY ) || hub->isKindOf( KINDOF_REPAIR_PAD )) )
						{
							if( bestFactory == nullptr || d < bestFactorySqr )
							{
								bestFactory = hub;
								bestFactorySqr = d;
							}
						}
					}

					// GeneralsX @feature ClaudeCode 19/12/2026 Janis: the way back goes round the known guns (AIPlayerSafeRoutes.cpp).
					Coord3D way;
					if( bestTunnel != nullptr && TheGameLogic->followsAIRules( AI_RULES_SAFE_ROUTES ) &&
						detourWaypoint( unit, *bestTunnel->getPosition(), FALSE, &way ) )
						routeMove( unit, *bestTunnel->getPosition() );
					else if( bestTunnel != nullptr )
						ai->aiEnter( bestTunnel, CMD_FROM_AI );
					else if( bestHeal != nullptr )
						routeMove( unit, *bestHeal->getPosition() );
					else if( bestFactory != nullptr )
						routeMove( unit, *bestFactory->getPosition() );
					else
						routeMove( unit, m_baseCenter );
				}
			}
		}
	}
}

const ThingTemplate *AIPlayer::cheapestCapturerTemplate()
{
	if( TheControlBar == nullptr )
		return nullptr;

	const ThingTemplate *best = nullptr;
	Int bestCost = 0;
	for( const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate() )
	{
		if( !t->isKindOf( KINDOF_INFANTRY ) || t->isKindOf( KINDOF_DOZER ) || !m_player->canBuild( t ) )
			continue;
		const Int cost = t->calcCostToBuild( m_player );
		if( cost <= 0 || (best != nullptr && cost >= bestCost) )
			continue;
		const CommandSet *set = TheControlBar->findCommandSet( t->friend_getCommandSetString() );
		if( set == nullptr )
			continue;
		Bool canCapture = FALSE;
		for( Int i = 0; i < MAX_COMMANDS_PER_SET; ++i )
		{
			const CommandButton *button = set->getCommandButton( i );
			if( button == nullptr || button->getCommandType() != GUI_COMMAND_SPECIAL_POWER )
				continue;
			const SpecialPowerTemplate *power = button->getSpecialPowerTemplate();
			if( power && power->getSpecialPowerType() == SPECIAL_INFANTRY_CAPTURE_BUILDING )
			{
				canCapture = TRUE;
				break;
			}
		}
		if( canCapture && findMaverickUnitFactory( t ) != nullptr )
		{
			best = t;
			bestCost = cost;
		}
	}
	return best;
}

void AIPlayer::doCapture()
{
	if( m_player == nullptr || !m_player->isPlayableSide() || !m_baseCenterSet )
		return;

	if( --m_captureTimer > 0 )
		return;
	m_captureTimer = (m_wingRole==WingFlank ? 2 : 5) * LOGICFRAMES_PER_SECOND;

	Object *capturer = TheGameLogic->findObjectByID( m_capturerID );
	if( capturer && (capturer->isEffectivelyDead() || capturer->getControllingPlayer() != m_player ||
		(m_wingRole==WingFlank && capturer->isContained())) )
		capturer = nullptr;
	if( capturer == nullptr )
	{
		m_capturerID = INVALID_ID;
		Team *defTeam = m_player->getDefaultTeam();
		if( defTeam )
		{
			for( DLINK_ITERATOR<Object> iter = defTeam->iterate_TeamMemberList(); !iter.done(); iter.advance() )
			{
				Object *obj = iter.cur();
				if( obj && !obj->isEffectivelyDead() && obj->getAI() && !isOilCapturer( obj->getID() ) &&
					(m_wingRole!=WingFlank || !obj->isContained()) &&
					obj->findSpecialPowerModuleInterface( SPECIAL_INFANTRY_CAPTURE_BUILDING ) != nullptr )
				{
					capturer = obj;
					m_capturerID = obj->getID();
					break;
				}
			}
		}
	}

	const Bool secureOil = TheGameLogic->usesWingCoordination() && m_wingRole == WingFlank;
	const Bool smart = TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES);
	if ((secureOil || smart) && capturer)
	{
		for (auto &id : m_scoutID)
			if (id == capturer->getID())
				id = INVALID_ID;
	}
	// Find nearest visible neutral tech building
	const Int me = m_player->getPlayerIndex();
	Object *target = nullptr;
	Real bestDistSqr = 0.0f;
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if( obj->isEffectivelyDead() || !obj->isKindOf( KINDOF_TECH_BUILDING ) || obj->isKindOf( KINDOF_IMMUNE_TO_CAPTURE ) )
			continue;
		if (smart && (!obj->isKindOf(KINDOF_CAPTURABLE) || captureTargetClaimed(obj, capturer, m_player))) continue;
		if( m_player->getRelationship( obj->getTeam() ) == ALLIES || obj->getControllingPlayer() == m_player )
			continue;
		if( !maverickKnowsAbout( obj, me ) )
			continue;
		if (TheGameLogic->followsAIRules(AI_RULES_CAPTURE_OWN_SIDE) && m_wingRole != WingFlank && !isOnOwnSide(*obj->getPosition()))
			continue;
		if (smart && capturer && capturer->getAI())
		{
			Coord3D approach = maverickComputeOffsetToward(*obj->getPosition(), *capturer->getPosition(), 75.0f);
			if (!TheAI->pathfinder()->clientSafeQuickDoesPathExist(capturer->getAI()->getLocomotorSet(), capturer->getPosition(), &approach)) continue;
		}
		const Bool laneOil=m_wingRole==WingFlank && wingDist(*obj->getPosition(),m_wingOil)<sqr(480.0f);
		if (!smart && secureOil && obj->getTemplate()->getName() != "TechOilDerrick")
			continue;
		// The oil capturers take the derricks.
		if (playsOil() && obj->getTemplate()->getName() == "TechOilDerrick")
			continue;
		if (!smart && TheGameLogic->usesWingSupport() && m_wingRole == WingFlank && !laneOil)
			continue;
		const Real d = m_wingRole==WingFlank ?
			wingDist(*obj->getPosition(),capturer ? *capturer->getPosition() : m_baseCenter) + (laneOil ? 0 : sqr(5000.0f)) :
			sqr( obj->getPosition()->x - m_baseCenter.x ) + sqr( obj->getPosition()->y - m_baseCenter.y );
		if( target == nullptr || d < bestDistSqr )
		{
			target = obj;
			bestDistSqr = d;
		}
	}

	if( target == nullptr )
		return;

	if( capturer == nullptr )
	{
		if( !scoutInQueue() )
		{
			Bool canBuildUnits = m_player->getCanBuildUnits();
			m_player->setCanBuildUnits( true );
			const ThingTemplate *tmpl = cheapestCapturerTemplate();
			if( tmpl && m_player->getMoney()->countMoney() >= 2 * (UnsignedInt)tmpl->calcCostToBuild( m_player ) )
			{
				queueMaverickDefaultTeamUnit( tmpl );
			}
			m_player->setCanBuildUnits( canBuildUnits );
		}
		return;
	}

	AIUpdateInterface *ai = capturer->getAI();
	// GeneralsX @feature Codex 21/12/2026 Capturers may reclaim any reachable tech structure.
	const Bool reclaim = smart || (TheGameLogic->usesWingSupport() && m_wingRole == WingFlank);
	if (!ai || capturer->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
		return;
	// A second order resets the facing and unpack timers, even while the
	// ability has not set IS_USING_ABILITY yet. Let it finish approaching.
	if (secureOil || smart)
	{
		auto capture = capturer->findSpecialAbilityUpdate(SPECIAL_INFANTRY_CAPTURE_BUILDING);
		if (capture && capture->isActive())
			return;
	}
	else if (!ai->isIdle() && (!reclaim || !ai->getCurrentVictim()) && (m_wingRole != WingFlank || ai->isMoving()))
		return;

	static const AsciiString captureUpgradeName( "Upgrade_InfantryCaptureBuilding" );
	const UpgradeTemplate *captureUpgrade = TheUpgradeCenter->findUpgrade( captureUpgradeName );
	SpecialPowerModuleInterface *mod = capturer->findSpecialPowerModuleInterface( SPECIAL_INFANTRY_CAPTURE_BUILDING );
	if( mod && captureUpgrade && mod->getPercentReady() < 1.0f && !m_player->hasUpgradeComplete( captureUpgrade ) )
	{
		buildUpgrade( captureUpgradeName );
		if (secureOil && !ai->isMoving() && wingDist(*capturer->getPosition(), *target->getPosition()) > sqr(180.0f))
			ai->aiMoveToPosition(target->getPosition(), CMD_FROM_AI);
		return;
	}

	if( mod && TheActionManager->canCaptureBuilding( capturer, target, CMD_FROM_AI ) )
	{
		// A completed approach can leave a stale goal while the infantry is idle.
		// Issue the capture at the derrick even if the path already ended there.
		mod->doSpecialPowerAtObject( target, 0 );
	}
	else
		ai->aiMoveToObject( target, CMD_FROM_AI );
}

void AIPlayer::doHijack()
{
	if( m_player == nullptr || !m_player->isPlayableSide() || !m_baseCenterSet )
		return;

	if( --m_hijackTimer > 0 )
		return;
	const Bool walking=useWalkingHijack() && TheGameLogic->getFrame()<(TheGameLogic->followsAIRules(AI_RULES_HIJACK_EXPANSION)?300u:210u)*LOGICFRAMES_PER_SECOND;
	m_hijackTimer = (walking ? 1 : 5) * LOGICFRAMES_PER_SECOND;

	// Leave the early opening's Hijacker available for the transport.
	// Once the opening closes, ordinary interception resumes.
	if (!walking && TheGameLogic->followsAIRules(AI_RULES_RAID_MUSTER) &&
	    TheGameLogic->getFrame() <= 180u * LOGICFRAMES_PER_SECOND &&
	    gameOpening() == OPENING_HIJACK_RUSH &&
	    (!TheGameLogic->followsAIRules(AI_RULES_HIJACK_RETREAT) ||
	     TheGameLogic->getFrame() >= m_raidAbortUntil || m_raidAbortRide != INVALID_ID))
	{
		m_hijackerID = INVALID_ID;
		return;
	}

	Object *thief = TheGameLogic->findObjectByID( m_hijackerID );
	if( thief && (thief->isEffectivelyDead() || thief->getControllingPlayer() != m_player) )
		thief = nullptr;
	if( thief == nullptr )
	{
		m_hijackerID = INVALID_ID;
		Team *defTeam = m_player->getDefaultTeam();
		if( defTeam )
		{
			for( DLINK_ITERATOR<Object> iter = defTeam->iterate_TeamMemberList(); !iter.done(); iter.advance() )
			{
				Object *obj = iter.cur();
				if( obj && !obj->isEffectivelyDead() && obj->getAI() && obj->isKindOf( KINDOF_INFANTRY ) &&
					strstr( obj->getTemplate()->getName().str(), "Hijacker" ) != nullptr &&
					!(obj->isContained() && TheGameLogic->followsAIRules( AI_RULES_TECHNICAL_RAIDS )) )
				{
					thief = obj;
					m_hijackerID = obj->getID();
					break;
				}
			}
		}
	}

	if( thief == nullptr )
		return;

	AIUpdateInterface *ai = thief->getAI();
	if (walking && thief->getID()==m_earlyFootHijacker && doOpeningHijack(thief)) return;
	if( ai == nullptr || !ai->isIdle() )
		return;

	const Int me = m_player->getPlayerIndex();
	const Coord3D *from = thief->getPosition();
	const Real reachSqr = sqr( 900.0f );
	Object *target = nullptr;
	Real bestDistSqr = 0.0f;

	// GeneralsX @feature ClaudeCode 19/12/2026 Janis: a hijacker is the easy way to steal a dozer, whose
	// army's buildings the AI can then build (AIPlayerForeignTech.cpp). An unguarded dozer comes first.
	// 20/12/2026 Janis: then an unguarded Overlord or Emperor, worth nearly as much; then any vehicle in reach as before.
	// 20/12/2026 Janis: the Stealth General's Hijacker is hidden on the move, so only detectors give it away. It
	// takes vehicles that attack our base or pass in the open, away from enemy buildings and known detectors, and
	// waits behind our army or at the edge of our base. Tested against hunting hidden anywhere, also for the first
	// 8 or 12 minutes only: those lost more Hijackers than they stole, this stole the most dozers and lost the fewest.
	const Bool unseen = TheGameLogic->followsAIRules( AI_RULES_STEALTH_HUNT ) && movesUnseen( thief );

	// Janis: a Hijacker is also a good first defense, against the first vehicle an enemy war factory sends for
	// our oil or into our base. An enemy vehicle on our ground goes before any hunt, for every Hijacker.
	if( TheGameLogic->followsAIRules( AI_RULES_STEALTH_HUNT ) )
	{
		Object *intruder = nullptr;
		Real intruderDist = 0.0f;
		for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
		{
			if( obj->isEffectivelyDead() || !obj->isKindOf( KINDOF_VEHICLE ) || obj->isKindOf( KINDOF_AIRCRAFT ) ||
				m_player->getRelationship( obj->getTeam() ) != ENEMIES || !maverickKnowsAbout( obj, me ) )
				continue;
			const Real d = wingDist( *obj->getPosition(), *from );
			if( d > sqr( 1500.0f ) || (intruder && d >= intruderDist) || !ownGround( *obj->getPosition() ) ||
				!usefulHijackVehicle(obj) || !TheActionManager->canHijackVehicle( thief, obj, CMD_FROM_AI ) )
				continue;
			intruder = obj;
			intruderDist = d;
		}
		if( intruder )
		{
			ai->aiEnter( intruder, CMD_FROM_AI );
			if( TheGlobalData->m_aiTrace )
				printf( "GX_HIJACK_DEFEND %u %d %d %s\n", TheGameLogic->getFrame(), me, int(intruder->getID()), intruder->getTemplate()->getName().str() );
			return;
		}
	}
	if( TheGameLogic->followsAIRules( AI_RULES_HIJACK_DOZERS ) )
	{
		Real bestWorth = 0.0f;
		for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
		{
			if( obj->isEffectivelyDead() || !obj->isKindOf( KINDOF_VEHICLE ) || obj->isKindOf( KINDOF_AIRCRAFT ) ||
				m_player->getRelationship( obj->getTeam() ) != ENEMIES || !maverickKnowsAbout( obj, me ) )
				continue;
			const Bool dozer = obj->isKindOf( KINDOF_DOZER );
			const Bool giant = strstr( obj->getTemplate()->getName().str(), "Overlord" ) || strstr( obj->getTemplate()->getName().str(), "Emperor" );
			if( !dozer && !giant )
				continue;
			const Real d = wingDist( *obj->getPosition(), *from );
			const Real worth = (dozer ? 3000.0f : 2500.0f) - 0.5f * sqrtf( d );
			if( d > sqr( 1600.0f ) || (target && worth <= bestWorth) || !usefulHijackVehicle(obj) || !TheActionManager->canHijackVehicle( thief, obj, CMD_FROM_AI ) )
				continue;
			Bool guarded = unseen && (detectorNear( *obj->getPosition(), HIJACK_DETECTOR_GAP ) || !openGround( *obj->getPosition() ));
			for( Object *g = TheGameLogic->getFirstObject(); !unseen && g && !guarded; g = g->getNextObject() )
				guarded = g != obj && !g->isEffectivelyDead() && g->isKindOf( KINDOF_CAN_ATTACK ) && !g->isKindOf( KINDOF_DOZER ) &&
					m_player->getRelationship( g->getTeam() ) == ENEMIES && maverickKnowsAbout( g, me ) &&
					wingDist( *g->getPosition(), *obj->getPosition() ) < sqr( dozer ? 300.0f : 200.0f );
			if( guarded )
				continue;
			target = obj;
			bestDistSqr = d;
			bestWorth = worth;
		}
		if( target )
		{
			ai->aiEnter( target, CMD_FROM_AI );
			if( TheGlobalData->m_aiTrace )
				printf( "GX_HIJACK %u %d %d %s\n", TheGameLogic->getFrame(), me, int(target->getID()), target->getTemplate()->getName().str() );
			return;
		}
	}

	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if( obj->isEffectivelyDead() || !obj->isKindOf( KINDOF_VEHICLE ) || obj->isKindOf( KINDOF_AIRCRAFT ) )
			continue;
		if( m_player->getRelationship( obj->getTeam() ) != ENEMIES )
			continue;
		if( !maverickKnowsAbout( obj, me ) )
			continue;
		const Real d = sqr( obj->getPosition()->x - from->x ) + sqr( obj->getPosition()->y - from->y );
		if( d > reachSqr )
			continue;
		if( unseen && (detectorNear( *obj->getPosition(), HIJACK_DETECTOR_GAP ) || !openGround( *obj->getPosition() )) )
			continue;
		if( usefulHijackVehicle(obj) && TheActionManager->canHijackVehicle( thief, obj, CMD_FROM_AI ) && (target == nullptr || d < bestDistSqr) )
		{
			target = obj;
			bestDistSqr = d;
		}
	}

	if( target != nullptr )
	{
		ai->aiEnter( target, CMD_FROM_AI );
		return;
	}
	Coord3D lurk;
	if( unseen )
	{
		// Janis: safer in company. With an army of ours out in the field it walks behind it.
		if( hijackerEscortSpot( thief, &lurk ) )
		{
			if( wingDist( lurk, *from ) > sqr( 150.0f ) )
			{
				ai->aiMoveToPosition( &lurk, CMD_FROM_AI );
				if( TheGlobalData->m_aiTrace )
					printf( "GX_HIJACK_ESCORT %u %d %d %.0f %.0f\n", TheGameLogic->getFrame(), me, int(thief->getID()), lurk.x, lurk.y );
			}
			return;
		}
		if( hijackerAmbushSpot( &lurk ) && wingDist( lurk, *from ) > sqr( 150.0f ) )
		{
			ai->aiMoveToPosition( &lurk, CMD_FROM_AI );
			if( TheGlobalData->m_aiTrace )
				printf( "GX_HIJACK_AMBUSH %u %d %d %.0f %.0f\n", TheGameLogic->getFrame(), me, int(thief->getID()), lurk.x, lurk.y );
		}
		return;
	}
	if( TheGameLogic->followsAIRules( AI_RULES_HIJACK_DOZERS ) && soleEnemyHasDozers() && hijackerLurkSpot( &lurk ) && wingDist( lurk, *from ) > sqr( 120.0f ) )
	{
		ai->aiMoveToPosition( &lurk, CMD_FROM_AI );
		if( TheGlobalData->m_aiTrace )
			printf( "GX_HIJACK_LURK %u %d %d %.0f %.0f\n", TheGameLogic->getFrame(), me, int(thief->getID()), lurk.x, lurk.y );
	}
}
