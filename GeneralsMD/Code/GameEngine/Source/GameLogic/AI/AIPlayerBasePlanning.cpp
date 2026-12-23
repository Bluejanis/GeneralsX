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

// AIPlayerBasePlanning.cpp ////////////////////////////////////////////////////////////////////
// Where the AI builds: its base area, supply centers, radar vans and secondary income.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"
#include "GameLogic/Module/HackInternetAIUpdate.h"

using namespace MaverickAI;


// Restrict fixed emplacements to the central approach and the lane to the oil.
Bool AIPlayer::wingDefenseSite(const Coord3D &pos) const
{
	if (!TheGameLogic->usesWingCoordination() || (m_wingRole != WingFlank && !isWingPocket()))
		return TRUE;
	const Real dx = pos.x - m_baseCenter.x, dy = pos.y - m_baseCenter.y;
	const Real d2 = sqr(dx) + sqr(dy);
	if (d2 < sqr(355.0f) || d2 > sqr(710.0f))
		return FALSE;
	auto faces = [&](Real x, Real y) {
		x -= m_baseCenter.x;
		y -= m_baseCenter.y;
		const Real dot = dx*x + dy*y;
		return dot > 0 && sqr(dot) > 0.76f * d2 * (sqr(x) + sqr(y));
	};
	return faces(1750.0f, 1750.0f) || (m_wingRole == WingFlank && faces(m_wingOil.x, m_wingOil.y));
}

Bool AIPlayer::deferBaseDefense(const ThingTemplate *plan) const
{
	if (TheGameLogic->usesWingSupport() && m_wingRole == WingFlank && strstr(plan->getName().str(), "StingerSite"))
		return TRUE;
	if (!plan->isKindOf(KINDOF_FS_BASE_DEFENSE))
		return FALSE;
	if (TheGameLogic->isNoRushEconomyPhase())
		return TRUE;
	if (!isRushAI() || TheGameLogic->getNoRushMinutes() || maverickTemplateHasModule(plan, "TunnelContain"))
		return FALSE;
	if (!TheGameLogic->usesTeamStrategy())
		return TheGameLogic->getFrame() < 180u * LOGICFRAMES_PER_SECOND && m_player->getSide().startsWith("GLA");
	return TheGameLogic->getFrame() < 180u * LOGICFRAMES_PER_SECOND && !rushIsStalled(m_player);
}

void AIPlayer::buildSpecificBuildingNearPosition(const AsciiString &thingName, const Coord3D *location)
{
	const ThingTemplate *tTemplate = TheThingFactory->findTemplate(thingName);
	if (!tTemplate || !location)
	{
		return;
	}

	// offset back towards the base.
	Coord2D offset;
	offset.x = location->x - m_baseCenter.x;
	offset.y = location->y - m_baseCenter.y;
	offset.normalize();

	Real angle = tTemplate->getPlacementViewAngle();

	// Accept the requested site if there is room, otherwise look nearby.
	Coord3D newPos = *location;
	Bool valid = TheBuildAssistant->isLocationLegalToBuild(location, tTemplate, angle,
		BuildAssistant::NO_OBJECT_OVERLAP, nullptr, m_player) == LBC_OK;
	if (!valid)
	{
		// Warn.
		AsciiString bldgName = tTemplate->getName();
		bldgName.concat(" - buildSpecificBuildingNearestTeam unable to place.  Attempting to adjust position.");
		TheScriptEngine->AppendDebugMessage( bldgName, false );
		// try to fix.
		Real posOffset;
		// Wiggle it a little :)
		for( posOffset = 0; posOffset < 2 * SUPPLY_CENTER_CLOSE_DIST; posOffset += 2 * PATHFIND_CELL_SIZE_F )
		{
			Real offset = posOffset / 2;
			Real xPos, yPos;
			yPos = location->y-offset;
			for( xPos = location->x - offset; xPos <= location->x + offset; xPos += PATHFIND_CELL_SIZE_F )
			{
				newPos.x = xPos;
				newPos.y = yPos;
				valid = TheBuildAssistant->isLocationLegalToBuild( &newPos, tTemplate, angle,
																						 BuildAssistant::CLEAR_PATH |
																						 BuildAssistant::TERRAIN_RESTRICTIONS |
																						 BuildAssistant::NO_OBJECT_OVERLAP,
																						 nullptr, m_player ) == LBC_OK;
				if( valid )
					break;

				newPos.y = yPos + posOffset;
				valid = TheBuildAssistant->isLocationLegalToBuild( &newPos, tTemplate, angle,
																						 BuildAssistant::CLEAR_PATH |
																						 BuildAssistant::TERRAIN_RESTRICTIONS |
																						 BuildAssistant::NO_OBJECT_OVERLAP,
																						 nullptr, m_player ) == LBC_OK;
			}

			if( valid )
				break;

			xPos = location->x - offset;
			for( yPos = location->y - offset; yPos <= location->y + offset; yPos += PATHFIND_CELL_SIZE_F )
			{
				newPos.x = xPos;
				newPos.y = yPos;
				valid = TheBuildAssistant->isLocationLegalToBuild( &newPos, tTemplate, angle,
																						 BuildAssistant::CLEAR_PATH |
																						 BuildAssistant::TERRAIN_RESTRICTIONS |
																						 BuildAssistant::NO_OBJECT_OVERLAP,
																						 nullptr, m_player ) == LBC_OK;
				if( valid )
					break;

				newPos.x = xPos + posOffset;
				valid = TheBuildAssistant->isLocationLegalToBuild( &newPos, tTemplate, angle,
																						 BuildAssistant::CLEAR_PATH |
																						 BuildAssistant::TERRAIN_RESTRICTIONS |
																						 BuildAssistant::NO_OBJECT_OVERLAP,
																						 nullptr, m_player ) == LBC_OK;
			}

			if( valid )
				break;
		}
	}
	if( valid )
	{
		newPos.z = 0; // All build list locations are ground relative.
		m_player->addToPriorityBuildList( thingName, &newPos, angle );
	}

	TheTerrainVisual->removeAllBibs();	// isLocationLegalToBuild adds bib feedback, turn it off.  jba.

}

void AIPlayer::shelterSuperweapon(const ThingTemplate *plan, BuildListInfo *info)
{
	if (!m_baseCenterSet || !ThePlayerList || !plan || !info)
		return;
	Real awayX = 0, awayY = 0;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		Coord3D start;
		if (p == m_player || !p->isPlayableSide() || !p->isPlayerActive() || !p->getDefaultTeam() ||
		    m_player->getRelationship(p->getDefaultTeam()) != ENEMIES || !maverickStartPositionLoc(p->getMpStartIndex(), &start))
			continue;
		const Real dx = m_baseCenter.x - start.x, dy = m_baseCenter.y - start.y;
		const Real len = WWMath::Sqrtf(dx * dx + dy * dy);
		if (len > 1.0f) { awayX += dx / len; awayY += dy / len; }
	}
	const Real len = WWMath::Sqrtf(awayX * awayX + awayY * awayY);
	if (len < 0.01f)
		return;
	awayX /= len; awayY /= len;
	const Coord3D *spot = info->getLocation();
	// Already behind the base center.
	if ((spot->x - m_baseCenter.x) * awayX + (spot->y - m_baseCenter.y) * awayY >= 120.0f)
		return;
	static const Real turns[] = { 0.0f, 0.44f, -0.44f, 0.87f, -0.87f, 1.31f, -1.31f };
	for (Real distance = 360.0f; distance >= 120.0f; distance -= 40.0f)
	{
		for (Real turn : turns)
		{
			const Real c = WWMath::Cos(turn), s = WWMath::Sin(turn);
			Coord3D pos;
			pos.x = m_baseCenter.x + (awayX * c - awayY * s) * distance;
			pos.y = m_baseCenter.y + (awayX * s + awayY * c) * distance;
			pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
			if (TheBuildAssistant->isLocationLegalToBuild(&pos, plan, info->getAngle(),
			        BuildAssistant::CLEAR_PATH | BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP,
			        nullptr, m_player) != LBC_OK)
				continue;
			TheTerrainVisual->removeAllBibs();
			if (TheGlobalData->m_aiTrace)
				printf("GX_SUPERWEAPON_SPOT %u %d %s %.0f %.0f -> %.0f %.0f\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(),
				       plan->getName().str(), spot->x, spot->y, pos.x, pos.y);
			pos.z = 0; // Build list locations are ground relative.
			info->setLocation(pos);
			return;
		}
	}
	TheTerrainVisual->removeAllBibs();
}

Bool AIPlayer::hasRadarVanOrOrder(const ThingTemplate *unit) const
{
	if (!unit || !isRadarVan(unit) || !isMaverickAI() ||
	    (!TheGameLogic->usesWingCoordination() && !TheGameLogic->followsAIRules(AI_RULES_WING_TACTICS)))
		return FALSE;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead())
			continue;
		if (isRadarVan(o->getTemplate()))
			return TRUE;
		auto production = o->getProductionUpdateInterface();
		if (production && production->countUnitTypeInQueue(unit))
			return TRUE;
	}
	return FALSE;
}

void MaverickAI::keepRadarVanAtBase(Object *unit, void *context)
{
	if (!unit || !isRadarVan(unit->getTemplate()) || unit->isEffectivelyDead() || unit->isContained())
		return;
	AIUpdateInterface *ai = unit->getAI();
	if (!ai)
		return;

	Coord3D *home = static_cast<Coord3D *>(context);
	const Coord3D *goal = ai->isMoving() ? ai->getGoalPosition() : nullptr;
	const auto away = [home](const Coord3D *point) {
		return sqr(point->x - home->x) + sqr(point->y - home->y) > sqr(350.0f);
	};
	if (goal ? away(goal) : away(unit->getPosition()))
		ai->aiMoveToPosition(home, CMD_FROM_AI);
}

Bool AIPlayer::isOnBaseLevel( const Coord3D *pos ) const
{
	Coord3D start;
	if( !maverickStartPositionLoc( m_player->getMpStartIndex(), &start ) )
		start = m_baseCenter;
	const Real MAX_HEIGHT_DIFFERENCE = 25.0f;
	return WWMath::Fabs( TheTerrainLogic->getGroundHeight( pos->x, pos->y ) - TheTerrainLogic->getGroundHeight( start.x, start.y ) ) <= MAX_HEIGHT_DIFFERENCE;
}

// The map marks the base of each start position with two areas.
static Bool isInBaseArea( Int startNdx, const Coord3D *pos )
{
	AsciiString name;
	name.format( "%s%d", INNER_PERIMETER, startNdx + 1 );
	const PolygonTrigger *inner = TheTerrainLogic->getTriggerAreaByName( name );
	name.format( "%s%d", OUTER_PERIMETER, startNdx + 1 );
	const PolygonTrigger *outer = TheTerrainLogic->getTriggerAreaByName( name );
	if( inner == nullptr && outer == nullptr )
		return TRUE; // This map does not tell, so the caller can only compare distances.

	ICoord3D point;
	point.x = REAL_TO_INT( pos->x );
	point.y = REAL_TO_INT( pos->y );
	point.z = 0;
	return (inner && inner->pointInTrigger( point )) || (outer && outer->pointInTrigger( point ));
}

Bool AIPlayer::isInOwnBase( const Coord3D *pos ) const
{
	return isOnBaseLevel( pos ) && isInBaseArea( m_player->getMpStartIndex(), pos ) &&
		sqr( pos->x - m_baseCenter.x ) + sqr( pos->y - m_baseCenter.y ) <= sqr( m_baseRadius * 1.5f );
}

Bool AIPlayer::hasPlannedSupplyCenter() const
{
	for( BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext() )
	{
		const ThingTemplate *tTemplate = TheThingFactory->findTemplate( info->getTemplateName() );
		if( tTemplate && tTemplate->isKindOf( KINDOF_FS_SUPPLY_CENTER ) && info->isPriorityBuild() && info->isBuildable() && info->getObjectID() == INVALID_ID )
			return TRUE;
	}
	return FALSE;
}

static void findWorkerOrWorkerFactory( Object *obj, void *userData )
{
	Bool *isFound = (Bool *)userData;
	if( *isFound || obj->isEffectivelyDead() )
		return;

	// The hole of a destroyed GLA building produces a worker to rebuild it.
	*isFound = obj->isKindOf( KINDOF_DOZER ) || obj->isKindOf( KINDOF_REBUILD_HOLE );
	const CommandSet *commandSet = TheControlBar->findCommandSet( obj->getCommandSetString() );
	for( Int i = 0; commandSet && i < MAX_COMMANDS_PER_SET && !*isFound; ++i )
	{
		const CommandButton *button = commandSet->getCommandButton( i );
		*isFound = button && button->getCommandType() == GUI_COMMAND_UNIT_BUILD &&
			button->getThingTemplate() && button->getThingTemplate()->isKindOf( KINDOF_DOZER );
	}
}

static Bool canRebuildBase( const Player *player )
{
	Bool isFound = FALSE;
	player->iterateObjects( findWorkerOrWorkerFactory, &isFound );
	return isFound;
}

// GeneralsX @bugfix Bluejanis 15/12/2026 The AI took the supplies of its own team.
Bool AIPlayer::isSupplySourceOfAlly( const Object *supplySource ) const
{
	if( TheGameLogic->isInSinglePlayerGame() || !m_baseCenterSet )
		return FALSE;

	const Coord3D *pos = supplySource->getPosition();
	const Real radius = SUPPLY_CENTER_CLOSE_DIST + supplySource->getGeometryInfo().getBoundingCircleRadius();
	PartitionFilterAcceptByKindOf filterCashGenerator( MAKE_KINDOF_MASK(KINDOF_CASH_GENERATOR), KINDOFMASK_NONE );
	PartitionFilterOnMap filterMapStatus;

	PartitionFilterPlayer filterOwn( m_player, true );
	PartitionFilter *ownFilters[] = { &filterCashGenerator, &filterOwn, &filterMapStatus, nullptr };
	if( ThePartitionManager->getClosestObject( pos, radius, FROM_BOUNDINGSPHERE_2D, ownFilters ) )
		return FALSE;

	PartitionFilterPlayerAffiliation filterAllies( m_player, ALLOW_ALLIES, true );
	PartitionFilter *allyFilters[] = { &filterCashGenerator, &filterAllies, &filterMapStatus, nullptr };
	if( ThePartitionManager->getClosestObject( pos, radius, FROM_BOUNDINGSPHERE_2D, allyFilters ) )
		return TRUE;

	const Real ownDistSqr = sqr( pos->x - m_baseCenter.x ) + sqr( pos->y - m_baseCenter.y );
	for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
	{
		Player *player = ThePlayerList->getNthPlayer( i );
		if( player == m_player || !player->isPlayerActive() || m_player->getRelationship( player->getDefaultTeam() ) != ALLIES )
			continue;

		if (TheGameLogic->usesTeamStrategy() && player->getPlayerType() == PLAYER_COMPUTER)
		{
			for (BuildListInfo *info = player->getBuildList(); info; info = info->getNext())
			{
				if (!info->isPriorityBuild() || !info->isBuildable() || info->getObjectID() != INVALID_ID)
					continue;
				const ThingTemplate *planned = TheThingFactory->findTemplate(info->getTemplateName());
				const Coord3D &site = *info->getLocation();
				if (planned && planned->isKindOf(KINDOF_FS_SUPPLY_CENTER) &&
					sqr(site.x - pos->x) + sqr(site.y - pos->y) < sqr(radius))
					return TRUE;
			}
		}

		Coord3D start;
		// The base areas of neighbors can overlap, then the closer base counts.
		if( maverickStartPositionLoc( player->getMpStartIndex(), &start ) &&
				sqr( pos->x - start.x ) + sqr( pos->y - start.y ) < ownDistSqr &&
				isInBaseArea( player->getMpStartIndex(), pos ) && canRebuildBase( player ) )
			return TRUE;
	}
	return FALSE;
}


// GeneralsX @bugfix Bluejanis 16/12/2026 The AI wasted money on supply centers next to enemy bases, when no known weapon reached them.
Bool AIPlayer::isCloserToEnemy( const Coord3D *pos ) const
{
	if( TheGameLogic->isInSinglePlayerGame() || !m_baseCenterSet )
		return FALSE;

	Real teamDistSqr = sqr( pos->x - m_baseCenter.x ) + sqr( pos->y - m_baseCenter.y );
	Real enemyDistSqr = FLT_MAX;
	for( const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		// Captured tech buildings and mines do not make a place safe.
		if( !obj->isKindOf( KINDOF_STRUCTURE ) || obj->isKindOf( KINDOF_TECH_BUILDING ) || obj->isKindOf( KINDOF_MINE ) || obj->isEffectivelyDead() )
			continue;

		const Relationship relation = m_player->getRelationship( obj->getTeam() );
		const Real distSqr = sqr( pos->x - obj->getPosition()->x ) + sqr( pos->y - obj->getPosition()->y );
		if( obj->getControllingPlayer() == m_player || relation == ALLIES )
			teamDistSqr = min( teamDistSqr, distSqr );
		else if( relation == ENEMIES && (!isMaverickAI() || maverickKnowsAbout( obj, m_player->getPlayerIndex() )) )
			enemyDistSqr = min( enemyDistSqr, distSqr );
	}

	// Everyone knows where the bases are, even when nobody has seen them yet.
	for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
	{
		Player *player = ThePlayerList->getNthPlayer( i );
		Coord3D start;
		if( player->isPlayerActive() && m_player->getRelationship( player->getDefaultTeam() ) == ENEMIES &&
				maverickStartPositionLoc( player->getMpStartIndex(), &start ) && canRebuildBase( player ) )
			enemyDistSqr = min( enemyDistSqr, sqr( pos->x - start.x ) + sqr( pos->y - start.y ) );
	}

	// The same 60/40 ratio as in findSupplyCenter: supplies in the middle stay available.
	return teamDistSqr * 0.4f > enemyDistSqr * 0.6f;
}

Bool MaverickAI::hasSuppliesNearby( const Object *supplyCenter )
{
	static const NameKeyType key_warehouseUpdate = NAMEKEY( "SupplyWarehouseDockUpdate" );
	const Coord3D *pos = supplyCenter->getPosition();
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if( !obj->isKindOf( KINDOF_STRUCTURE ) || !obj->isKindOf( KINDOF_SUPPLY_SOURCE ) )
			continue;
		const SupplyWarehouseDockUpdate *warehouse = (const SupplyWarehouseDockUpdate *)obj->findUpdateModule( key_warehouseUpdate );
		const Real radius = SUPPLY_CENTER_CLOSE_DIST + obj->getGeometryInfo().getBoundingCircleRadius();
		if( warehouse && warehouse->getBoxesStored() > 0 &&
				sqr( pos->x - obj->getPosition()->x ) + sqr( pos->y - obj->getPosition()->y ) <= sqr( radius + supplyCenter->getGeometryInfo().getBoundingCircleRadius() ) )
			return TRUE;
	}
	return FALSE;
}

static void findCenterWithSupplies( Object *obj, void *userData )
{
	static const NameKeyType key_centerUpdate = NAMEKEY( "SupplyCenterDockUpdate" );
	Bool *isFound = (Bool *)userData;
	if( !*isFound && !obj->isEffectivelyDead() && obj->isKindOf( KINDOF_CASH_GENERATOR ) && obj->findUpdateModule( key_centerUpdate ) )
		*isFound = hasSuppliesNearby( obj );
}

// GeneralsX @bugfix Bluejanis 16/12/2026 A poor AI spent everything on units and never had enough for the next supply center.
Bool AIPlayer::isOutOfSupplies() const
{
	Bool isFound = FALSE;
	m_player->iterateObjects( findCenterWithSupplies, &isFound );
	return !isFound;
}

Bool AIPlayer::isSavingForSupplyCenter()
{
	if( !isMaverickAI() || TheGameLogic->isInSinglePlayerGame() )
		return FALSE;

	for( BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext() )
	{
		if( info->getObjectID() != INVALID_ID || !info->isPriorityBuild() || !info->isBuildable() )
			continue;
		const ThingTemplate *tmpl = TheThingFactory->findTemplate( info->getTemplateName() );
		if( tmpl && tmpl->isKindOf( KINDOF_CASH_GENERATOR ) && isLocationSafe( info->getLocation(), tmpl ) && !isCloserToEnemy( info->getLocation() ) )
			return m_player->getMoney()->countMoney() < (UnsignedInt)tmpl->calcCostToBuild( m_player ) && isOutOfSupplies();
	}
	return FALSE;
}

void AIPlayer::queueNextSupplyCenter()
{
	AsciiString supplyCenterName;
	for( BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext() )
	{
		if( !info->isSupplyBuilding() || info->getTemplateName().isEmpty() )
			continue;
		const ThingTemplate *tmpl = TheThingFactory->findTemplate( info->getTemplateName() );
		if( tmpl && tmpl->isKindOf( KINDOF_STRUCTURE ) && tmpl->isKindOf( KINDOF_CASH_GENERATOR ) )
		{
			supplyCenterName = info->getTemplateName();
			break;
		}
	}
	if( supplyCenterName.isEmpty() )
		return;

	if( findSupplyCenter( 1000 ) != nullptr )
	{
		buildBySupplies( 1000, supplyCenterName );
	}
}

// GeneralsX @feature ClaudeCode 21/12/2026 Internet Center first, then spread-out spots behind the base.
void AIPlayer::placeHackers()
{
	Object *center = nullptr;
	for (Object *o = TheGameLogic->getFirstObject(); o && !center; o = o->getNextObject())
		if (o->getControllingPlayer() == m_player && o->isKindOf(KINDOF_STRUCTURE) && !o->isEffectivelyDead() &&
		    !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !o->testStatus(OBJECT_STATUS_SOLD) && o->getContain() &&
		    strstr(o->getTemplate()->getName().str(), "InternetCenter"))
			center = o;
	Int room = center ? center->getContain()->getContainMax() - Int(center->getContain()->getContainCount()) : 0;
	for (Object *obj = TheGameLogic->getFirstObject(); obj && room > 0; obj = obj->getNextObject())
		if (obj->getControllingPlayer() == m_player && obj->isKindOf(KINDOF_MONEY_HACKER) && !obj->isEffectivelyDead() &&
		    !obj->getContainedBy() && obj->getAI() && obj->getAI()->getGoalObject() == center)
			--room;

	Coord2D away = { 0.0f, 0.0f };
	Real nearest = 0.0f;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *player = ThePlayerList->getNthPlayer(i);
		Coord3D start;
		if (!player || !player->isPlayerActive() || m_player->getRelationship(player->getDefaultTeam()) != ENEMIES ||
		    !maverickStartPositionLoc(player->getMpStartIndex(), &start) || !canRebuildBase(player))
			continue;
		const Real d = sqr(start.x - m_baseCenter.x) + sqr(start.y - m_baseCenter.y);
		if (d > 1.0f && (nearest == 0.0f || d < nearest))
		{
			nearest = d;
			away.x = (m_baseCenter.x - start.x) / WWMath::Sqrtf(d);
			away.y = (m_baseCenter.y - start.y) / WWMath::Sqrtf(d);
		}
	}

	Int slot = 0;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getTeam() != m_player->getDefaultTeam() || !obj->isKindOf(KINDOF_MONEY_HACKER) ||
			obj->isEffectivelyDead() || obj->getContainedBy() || !obj->getAI())
			continue;
		AIUpdateInterface *ai = obj->getAI();
		if (center && ai->getGoalObject() == center)
			continue;
		const HackInternetAIInterface *hack = ai->getHackInternetAIInterface();
		const Bool hacking = hack && hack->isHacking();
		if (room > 0 && (ai->isIdle() || hacking) && center->getContain()->isValidContainerFor(obj, TRUE))
		{
			--room;
			ai->aiEnter(center, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_HACKER_SPOT %u %d %d -1 %.0f %.0f\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(),
				       int(obj->getID()), center->getPosition()->x, center->getPosition()->y);
			continue;
		}
		const Int index = slot++;
		if (!ai->isIdle())
			continue;
		if (away.x != 0.0f || away.y != 0.0f)
		{
			// Rows of six, 45 apart, starting half the base radius behind the center.
			const Real behind = clamp(120.0f, 0.5f * m_baseRadius, 300.0f) + 45.0f * (index / 6);
			const Real side = 45.0f * (index % 6) - 112.5f;
			Coord3D spot = { m_baseCenter.x + away.x * behind - away.y * side, m_baseCenter.y + away.y * behind + away.x * side, 0.0f };
			spot.z = TheTerrainLogic->getGroundHeight(spot.x, spot.y);
			const Real off = sqr(obj->getPosition()->x - spot.x) + sqr(obj->getPosition()->y - spot.y);
			if (off > sqr(90.0f) && isLocationSafe(&spot, obj->getTemplate()) &&
			    TheAI->pathfinder()->clientSafeQuickDoesPathExist(ai->getLocomotorSet(), obj->getPosition(), &spot))
			{
				ai->aiMoveToPosition(&spot, CMD_FROM_AI);
				if (TheGlobalData->m_aiTrace)
					printf("GX_HACKER_SPOT %u %d %d %d %.0f %.0f\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(),
					       int(obj->getID()), index, spot.x, spot.y);
				continue;
			}
		}
		ai->aiHackInternet(CMD_FROM_AI);
	}
}

// GeneralsX @feature ClaudeCode 22/12/2026 Money still in the supply piles next to our supply centers.
Int AIPlayer::suppliesLeft() const
{
	static const NameKeyType key_centerUpdate = NAMEKEY( "SupplyCenterDockUpdate" );
	static const NameKeyType key_warehouseUpdate = NAMEKEY( "SupplyWarehouseDockUpdate" );
	const Object *centers[16];
	Int count = 0;
	for( Object *obj = TheGameLogic->getFirstObject(); obj && count < 16; obj = obj->getNextObject() )
		if( obj->getControllingPlayer() == m_player && !obj->isEffectivelyDead() && obj->isKindOf( KINDOF_CASH_GENERATOR ) &&
		    obj->findUpdateModule( key_centerUpdate ) )
			centers[count++] = obj;
	Int boxes = 0;
	for( Object *obj = TheGameLogic->getFirstObject(); obj && count; obj = obj->getNextObject() )
	{
		if( !obj->isKindOf( KINDOF_STRUCTURE ) || !obj->isKindOf( KINDOF_SUPPLY_SOURCE ) )
			continue;
		const SupplyWarehouseDockUpdate *warehouse = (const SupplyWarehouseDockUpdate *)obj->findUpdateModule( key_warehouseUpdate );
		if( !warehouse || warehouse->getBoxesStored() <= 0 )
			continue;
		const Real radius = SUPPLY_CENTER_CLOSE_DIST + obj->getGeometryInfo().getBoundingCircleRadius();
		for( Int i = 0; i < count; ++i )
			if( sqr( centers[i]->getPosition()->x - obj->getPosition()->x ) + sqr( centers[i]->getPosition()->y - obj->getPosition()->y ) <=
			    sqr( radius + centers[i]->getGeometryInfo().getBoundingCircleRadius() ) )
			{
				boxes += warehouse->getBoxesStored();
				break;
			}
	}
	return boxes * TheGlobalData->m_baseValuePerSupplyBox;
}

// Behind the base, on the side away from the nearest enemy base: 'behind' along that line, 'side' across it.
Bool AIPlayer::rearSpot(Real behind, Real side, Coord3D *spot) const
{
	Coord2D away = { 0.0f, 0.0f };
	Real nearest = 0.0f;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *player = ThePlayerList->getNthPlayer(i);
		Coord3D start;
		if (!player || !player->isPlayerActive() || m_player->getRelationship(player->getDefaultTeam()) != ENEMIES ||
		    !maverickStartPositionLoc(player->getMpStartIndex(), &start) || !canRebuildBase(player))
			continue;
		const Real d = sqr(start.x - m_baseCenter.x) + sqr(start.y - m_baseCenter.y);
		if (d > 1.0f && (nearest == 0.0f || d < nearest))
		{
			nearest = d;
			away.x = (m_baseCenter.x - start.x) / WWMath::Sqrtf(d);
			away.y = (m_baseCenter.y - start.y) / WWMath::Sqrtf(d);
		}
	}
	if (nearest == 0.0f)
		return FALSE;
	spot->x = m_baseCenter.x + away.x * behind - away.y * side;
	spot->y = m_baseCenter.y + away.y * behind + away.x * side;
	spot->z = TheTerrainLogic->getGroundHeight(spot->x, spot->y);
	return TRUE;
}

// GeneralsX @feature Codex 16/12/2026 Reinvest in a faction's renewable income as the match progresses.
// TRUE while the AI holds its money back for renewable income (from the steady economy rules on); hold, if given,
// receives the price it holds back.
Bool AIPlayer::investInSecondaryIncome(Int *hold)
{
	const UnsignedInt minute = TheGameLogic->getFrame() / (60u * LOGICFRAMES_PER_SECOND);
	const Bool adaptive = TheGameLogic->usesTeamStrategy();
	const UnsignedInt firstIncomeMinute = (adaptive ? TheGameLogic->getNoRushMinutes() != 0 : TheGameLogic->isNoRushActive()) ? 2u :
		(adaptive && (openingStyle(m_player) == 1 || rushIsStalled(m_player)) ? 3u : 4u);
	if (minute < firstIncomeMinute || !m_baseCenterSet || TheGameLogic->isInSinglePlayerGame())
		return FALSE;

	// A production exit or an evacuation can leave a hacker idle.
	// GeneralsX @feature ClaudeCode 21/12/2026 Janis: hackers hacked where they left the barracks, often at the
	// front (on average 400-650 from the base center in his Defcon 6 game), and died there. Now the Internet
	// Center is filled first, field hackers included; the rest walk to spots spread out behind the base, on
	// the side away from the nearest enemy base, and hack there.
	if (!TheGameLogic->followsAIRules(AI_RULES_CAPTURE_BUILDER_HACKERS) || !isMaverickAI())
	{
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getTeam() == m_player->getDefaultTeam() && obj->isKindOf(KINDOF_MONEY_HACKER) &&
				!obj->isEffectivelyDead() && !obj->getContainedBy() && obj->getAI() && obj->getAI()->isIdle())
				obj->getAI()->aiHackInternet(CMD_FROM_AI);
		}
	}
	else
		placeHackers();

	const auto isIncomeStructure = [](const ThingTemplate *tmpl) {
		return tmpl->isKindOf(KINDOF_FS_BLACK_MARKET) || tmpl->isKindOf(KINDOF_FS_SUPPLY_DROPZONE);
	};
	const Int incomeStructures = m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_FS_BLACK_MARKET), KINDOFMASK_NONE) +
		m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_FS_SUPPLY_DROPZONE), KINDOFMASK_NONE);
	const UnsignedInt cash = m_player->getMoney()->countMoney();
	const Int elapsed = static_cast<Int>(minute - firstIncomeMinute);
	const Int surplus = cash >= 12000 ? 3 : (cash >= 6500 ? 1 : 0);
	Int target = adaptive ? min(14, 1 + elapsed / 2 + surplus + (TheGameLogic->isNoRushActive() ? elapsed / 3 : 0))
		: min(5, 1 + elapsed / 2);
	// Once existing sources run dry, spend available funds on renewable income.
	UnsignedInt reserve = isOutOfSupplies() ? 0 : 500;

	// GeneralsX @feature ClaudeCode 22/12/2026 Janis: the main supplies run out, and the AIs of his Defcon 6 game were
	// dry by mid-game: two of the three USA AIs never built a Supply Drop Zone because they never held its price
	// at the moment of the check. While the supplies near our supply centers run low, renewable income comes
	// first: one more of it, no reserve, and the money is held back for it instead of going into units.
	const Bool steady = TheGameLogic->followsAIRules(AI_RULES_STEADY_ECONOMY) && isMaverickAI();
	const Int left = steady ? suppliesLeft() : 0;
	const Bool runningLow = steady && left < 10000;
	if (runningLow)
	{
		target = min(14, target + (left == 0 ? 2 : 1));
		reserve = 0;
	}
	const ThingTemplate *savingFor = nullptr;
	const Int hackers = m_player->countObjects(MAKE_KINDOF_MASK(KINDOF_MONEY_HACKER), KINDOFMASK_NONE);
	Object *builder = nullptr;

	// The Internet Center keeps eight hackers safe at the back of the base; it is built once four hack.
	if (steady && hackers >= 4)
	{
		for (const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate())
		{
			if (!t->isKindOf(KINDOF_STRUCTURE) || !strstr(t->getName().str(), "InternetCenter") || !m_player->canBuild(t))
				continue;
			Int own = 0;
			m_player->countObjectsByThingTemplate(1, &t, TRUE, &own, FALSE);
			Bool planned = FALSE;
			for (BuildListInfo *info = m_player->getBuildList(); info && !planned; info = info->getNext())
				planned = info->getTemplateName() == t->getName() && info->isPriorityBuild() && info->isBuildable() &&
				    info->getObjectID() == INVALID_ID;
			if (own || planned)
				break;
			if (cash < UnsignedInt(t->calcCostToBuild(m_player)))
			{
				savingFor = t;
				break;
			}
			builder = findDozer(&m_baseCenter);
			Coord3D spot;
			if (builder && TheBuildAssistant->canMakeUnit(builder, t) == CANMAKE_OK &&
			    rearSpot(clamp(120.0f, 0.5f * m_baseRadius, 300.0f), 0.0f, &spot) && isLocationSafe(&spot, t))
			{
				buildSpecificBuildingNearPosition(t->getName(), &spot);
				if (TheGlobalData->m_aiTrace)
					printf("GX_INCOME_BUILD %u %d %s %u %d\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), t->getName().str(), cash, left);
				return FALSE;
			}
			break;
		}
	}

	for (const ThingTemplate *income = TheThingFactory->firstTemplate(); income; income = income->friend_getNextTemplate())
	{
		const Bool isHacker = income->isKindOf(KINDOF_MONEY_HACKER);
		if ((!isHacker && !isIncomeStructure(income)) || !m_player->canBuild(income))
			continue;

		const Bool wanted = isHacker ? hackers < 2*target : incomeStructures < target;
		if (cash < UnsignedInt(income->calcCostToBuild(m_player)) + reserve)
		{
			if (wanted && (!savingFor || income->calcCostToBuild(m_player) < savingFor->calcCostToBuild(m_player)))
				savingFor = income;
			continue;
		}

		if (isHacker)
		{
			if (wanted && queueMaverickDefaultTeamUnit(income))
				return FALSE;
			continue;
		}

		if (!wanted)
			continue;
		for (BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext())
		{
			const ThingTemplate *planned = TheThingFactory->findTemplate(info->getTemplateName());
			if (planned && isIncomeStructure(planned) && info->isPriorityBuild() &&
				info->isBuildable() && info->getObjectID() == INVALID_ID &&
				isLocationSafe(info->getLocation(), planned) &&
				(!planned->isKindOf(KINDOF_CASH_GENERATOR) || !isCloserToEnemy(info->getLocation())))
				return FALSE;
		}

		if (!builder)
			builder = findDozer(&m_baseCenter);
		if (!builder)
			return FALSE;
		if (TheBuildAssistant->canMakeUnit(builder, income) == CANMAKE_OK && isLocationSafe(&m_baseCenter, income))
		{
			buildSpecificBuildingNearPosition(income->getName(), &m_baseCenter);
			if (steady && TheGlobalData->m_aiTrace)
				printf("GX_INCOME_BUILD %u %d %s %u %d\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), income->getName().str(), cash, left);
			return FALSE;
		}
	}

	// Hold the money back only while the supplies run low, nothing attacks the base, and the price can still be
	// reached: with no supplies left at all, half of it in hand.
	if (!runningLow || !savingFor ||
	    (left == 0 && 2 * cash < UnsignedInt(savingFor->calcCostToBuild(m_player))) ||
	    armedValueNear(m_baseCenter, max(300.0f, 1.5f * m_baseRadius), FALSE) > 0)
		return FALSE;
	// GeneralsX @feature ClaudeCode 22/12/2026 Janis: income and army both, all the time, also against stronger armies:
	// without income an AI runs dry and loses anyway. The units keep training on what is not held back, and a building
	// is saved for only while a builder is free to put it down at once.
	if (TheGameLogic->followsAIRules(AI_RULES_INCOME_WITH_ARMY) && !savingFor->isKindOf(KINDOF_MONEY_HACKER) && !idleBuilder())
		return FALSE;
	if (hold)
		*hold = savingFor->calcCostToBuild(m_player);
	if (TheGlobalData->m_aiTrace)
		printf("GX_INCOME_SAVE %u %d %s %u %d\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), savingFor->getName().str(), cash, left);
	return TRUE;
}
