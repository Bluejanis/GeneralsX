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

// MaverickAI.h //////////////////////////////////////////////////////////////////////////////////
// Shared by the AIPlayer source files: their includes and the helpers they share.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/GameMemory.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/Recorder.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "Common/TunnelTracker.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/PlayerList.h"
#include "Common/ActionManager.h"
#include "Common/BuildAssistant.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/WellKnownKeys.h"
#include "Common/Xfer.h"
#include "GameClient/ControlBar.h"
#include "GameClient/TerrainVisual.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameInfo.h"
#include "GameLogic/Object.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/Module/SpecialAbilityUpdate.h"
#include "GameLogic/TeamRecruitment.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/AutoHealBehavior.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include "GameLogic/Module/PropagandaTowerBehavior.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RebuildHoleBehavior.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include <vector>

#define SUPPLY_CENTER_CLOSE_DIST (20*PATHFIND_CELL_SIZE_F)

namespace MaverickAI
{

Bool hasSuppliesNearby(const Object *supplyCenter);
// Supply trucks cannot unlock foreign technology and have little value to GLA.
inline Bool usefulHijackVehicle(const Object *o)
{
	return !TheGameLogic->followsAIRules(AI_RULES_HIJACK_TARGET_VALUE) ||
	    (!o->isKindOf(KINDOF_HARVESTER) && !o->isKindOf(KINDOF_IMMOBILE));
}
ObjectID activeCaptureTarget(const Object *unit);
Bool captureTargetClaimed(const Object *target, const Object *except, const Player *player);

struct MaverickCombatAllyInfo
{
	Object *obj;
	Real x;
	Real y;
	Bool canAttack;
	Int neighbors350;
	Int neighbors450;
};

struct OffensivePlan
{
	Coord3D rally{};
	Object *target = nullptr;
	Bool shared = FALSE;
	Bool staging = FALSE;
	Bool launch = FALSE;
	Bool early = FALSE;	///< launched off the clock, our side being much stronger
	Real force = 0.0f;	///< our side's ground army (from the whole-army weighing on)
	Real threat = 0.0f;	///< what a wave on the target has to beat
};

// What doTactics saw this pass, for commandTeams.
struct TacticsScan
{
	UnsignedInt now;
	Real homeRadiusSqr;
	Int me;
	Bool baseUnderAttack;
	const Team *const *assemblingTeams;
	Int numAssembling;
	Object *flankHarvester;
	Int totalGroundCombat;
	Coord3D exposedSupplyPos;
	Bool hasExposedSupply;
	Object *exposedArtillery;
	Object *threatenedRaider;
	Bool defendingHome;
	Bool adaptive;
	OffensivePlan plan;
	Bool assemble;
};

Real wingDist(const Coord3D &a, const Coord3D &b);
Bool wingAA(const Object *unit);
Bool wingFinished(const Object *obj);
Int openingStyle(const Player *player);
Bool rushIsStalled(Player *player);
UnsignedInt mobilizationFrames();
Bool preparingArmy();
Bool maverickTemplateHasModule( const ThingTemplate *tmpl, const char *moduleName );
Bool maverickTemplateHasContain( const ThingTemplate *tmpl );
Bool maverickTemplateCanAttackAir( const ThingTemplate *tmpl );
Bool maverickTemplatePreferredAgainst( const ThingTemplate *tmpl, KindOfType kind );
Real maverickTemplateMaxWeaponRange( const ThingTemplate *tmpl );
Bool isRadarVan(const ThingTemplate *unit);
void keepRadarVanAtBase(Object *unit, void *context);
Bool maverickStartPositionLoc( Int startNdx, Coord3D *pos );
Bool maverickKnowsAbout( const Object *obj, Int observerNdx );
Bool maverickHasPropagandaBehavior( const Object *obj );
Bool maverickIsMobileHealer( const Object *obj );
Bool maverickCanAutoHealUnit( const Object *healer, const Object *unit );
Bool maverickTemplateHasPropagandaBehavior( const ThingTemplate *tmpl );
Bool maverickIsSafeHub( const Object *hub, const AIInfluenceMap &influence );
Real maverickCombatPower( const Object *obj );
Real maverickAttackRange( const Object *obj );
Real maverickGroundReach( const Object *obj );
Bool maverickFindBestSafeStep( const AIInfluenceMap &inf, const Coord3D &pos, const Coord3D &baseCenter, Real stepDist, Coord3D &outPos );
Real maverickScoreTarget( const Object *attacker, const Object *enemy );
Bool maverickIsPureAASupport( const Object *unit );
Bool maverickInTeamArray( const Team *team, const Team *const *arr, Int count );
Bool maverickIsLongRangeSiege( const Object *unit );
Bool maverickIsArtilleryTemplate( const ThingTemplate *tmpl );
Bool maverickIsHeavyFrontliner( const Object *unit );
Bool maverickIsBound( Object *unit );
Bool maverickIsMobileAA( Object *unit );
Bool maverickTemplateMissileAA( const ThingTemplate *tmpl );
Int wingWorth( const Object *target );
Bool wingIsHelicopter(const Object *target);
Bool wingEligibleTarget(const Object *target);
Real wingLaserRange(const ThingTemplate *type);
Bool wingLaserCovered(const Object *target, const Player *player);
Object *wingPartialTarget(Object *jet, Player *player, Object *const *guns, Int gunCount, Bool routes);
Int wingJetsFor( Object *jet, const Object *target, Int fewest, Real share );
void wingSecondFactory( Player *player, Object **jets, Int count, Object *const *factories, const Int *need, const Real *score, Int factoryCount, const Object *first );
void wingFronts( Player *player, const Coord3D &home, Object *const *aa, Int guns, Bool *busy, Coord3D *front, Int *fronts );
Int maverickSiegeValue( const Object *structure, Bool poweredDefenses = FALSE );
Coord3D maverickComputeOffsetToward( const Coord3D &from, const Coord3D &toward, Real dist );
void maverickBuildCombatAllies( const Player *player, std::vector<MaverickCombatAllyInfo> &out );
Bool rushKiteTransport(Object *unit, const Player *player, const AIInfluenceMap &influence);
void rushUseHelix(Object *helix, Player *player, const Coord3D &home, const Coord3D *rally);
void rushUseRaptor(Object *raptor, const Player *player);
void rushUseCombatChinook(Object *chinook, Player *player, const Coord3D &home, const Coord3D *rally);
Int rushHelixGunners();
Bool wingOilBlocked(Player *player, Object *oil);
Bool wingRouteUnsafe(const Coord3D &from, const Coord3D &to, const Coord3D &gun, Bool routes);
Bool wingLegSeen(Int playerIndex, const Coord3D &from, const Coord3D &to);
Bool isSneakAttackTunnel(const Object *obj);
Int alliedArmyNear(const Player *player, const Coord3D &pos, Real range);
void localGroundPower(const Player *player, const Coord3D &pos, Real range, Real *friendly, Real *enemy);
}
