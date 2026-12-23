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

// AIPlayerRaptorSorties.cpp ///////////////////////////////////////////////////////////////////
// Raptor and Stealth Fighter sorties of the Air Force wing.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"
#include "Common/PlayerTemplate.h"

using namespace MaverickAI;

// Between the nearest enemy start on Defcon 6 (2195) and on Twilight Flame (2828).
static constexpr Real kMixedWingEnemyRange = 2500.0f;


// GeneralsX @feature Codex 21/12/2026 Sneak Attack exits are urgent; do not keep launching from an overrun airfield.
Bool AIPlayer::wingEmergency()
{
	Object *exit = nullptr;
	std::vector<Object *> guns, fields, jets, exits;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || o->isContained()) continue;
		const auto relation = m_player->getRelationship(o->getTeam());
		if (relation == ALLIES || o->getControllingPlayer() == m_player)
		{
			if (o->isKindOf(KINDOF_FS_AIRFIELD) && wingFinished(o)) fields.push_back(o);
			if (o->getControllingPlayer() == m_player && o->getAI() && strstr(o->getTemplate()->getName().str(), "JetRaptor")) jets.push_back(o);
			continue;
		}
		if (relation != ENEMIES || !maverickKnowsAbout(o, m_player->getPlayerIndex()) || TheGameLogic->isNoRushProtected(o, m_player)) continue;
		if (o->isKindOf(KINDOF_CAN_ATTACK) && !o->isKindOf(KINDOF_AIRCRAFT) && maverickTemplateCanAttackAir(o->getTemplate()) &&
		    !(m_player->getSide() == "AmericaAirForceGeneral" && maverickTemplateMissileAA(o->getTemplate()))) guns.push_back(o);
		if (isSneakAttackTunnel(o) && o->getContain()) exits.push_back(o);
	}
	Real nearestExit = sqr(1000.0f);
	for (Object *candidate : exits)
	{
		Real d = wingDist(*candidate->getPosition(), m_baseCenter);
		for (Object *field : fields)
			if (field->getControllingPlayer() == m_player) d = min(d, wingDist(*candidate->getPosition(), *field->getPosition()));
		if (d < nearestExit) { exit = candidate; nearestExit = d; }
	}
	if (!exit) return FALSE;
	const Coord3D &at = *exit->getPosition();
	auto threatened = [&](const Coord3D &p) {
		for (Object *gun : guns) if (wingDist(p, *gun->getPosition()) < sqr(450.0f)) return TRUE;
		return FALSE;
	};
	const Bool covered = threatened(at);
	Int sent = 0;
	// The base is lost to the tunnel anyway if nobody answers it: strike guns and exit together, whatever it costs.
	std::vector<Object *> exitGuns;
	Int armed = 0;
	Bool storm = FALSE;
	if (covered && TheGameLogic->followsAIRules(AI_RULES_MASSED_WING))
	{
		for (Object *gun : guns) if (wingDist(at, *gun->getPosition()) < sqr(450.0f)) exitGuns.push_back(gun);
		for (Object *jet : jets)
		{
			const Weapon *weapon = jet->getCurrentWeapon();
			const BodyModuleInterface *body = jet->getBodyModule();
			armed += weapon && weapon->getRemainingAmmo() && body && body->getHealth() >= body->getMaxHealth() / 2;
		}
		storm = armed >= max(6, 2 * (Int)exitGuns.size());
	}
	for (Object *jet : jets)
	{
		AIUpdateInterface *ai = jet->getAI();
		const Weapon *weapon = jet->getCurrentWeapon();
		if (storm && weapon && weapon->getRemainingAmmo())
		{
			const BodyModuleInterface *body = jet->getBodyModule();
			if (body && body->getHealth() >= body->getMaxHealth() / 2)
			{
				Object *victim = sent < 2 * (Int)exitGuns.size() ? exitGuns[sent / 2] : exit;
				++sent;
				if (ai->getCurrentVictim() != victim) ai->aiAttackObject(victim, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
				continue;
			}
		}
		Bool safe = !covered;
		for (Object *gun : guns)
			if (wingRouteUnsafe(*jet->getPosition(), at, *gun->getPosition(), TRUE)) safe = FALSE;
		if (safe && weapon && weapon->getRemainingAmmo() && sent < 4 &&
		    jet->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, exit, CMD_FROM_AI) >= ATTACKRESULT_POSSIBLE_AFTER_MOVING)
		{
			++sent;
			if (ai->getCurrentVictim() != exit) ai->aiAttackObject(exit, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			continue;
		}
		if (!threatened(*jet->getPosition()) && ai->getCurrentVictim() != exit) continue;
		Object *safeField = nullptr;
		for (Object *field : fields)
			if (!threatened(*field->getPosition()) && (!safeField || wingDist(*jet->getPosition(), *field->getPosition()) < wingDist(*jet->getPosition(), *safeField->getPosition()))) safeField = field;
		if (safeField)
		{
			if (ai->getGoalObject() != safeField) ai->aiEnter(safeField, CMD_FROM_AI);
		}
		else if (weapon && weapon->getRemainingAmmo())
		{
			Coord3D safePos = *jet->getPosition();
			const Object *nearestThreat = exit;
			for (Object *gun : guns) if (wingDist(safePos, *gun->getPosition()) < wingDist(safePos, *nearestThreat->getPosition())) nearestThreat = gun;
			const Coord3D *p = nearestThreat->getPosition();
			const Real dx = safePos.x - p->x, dy = safePos.y - p->y;
			const Real len = max(1.0f, WWMath::Sqrtf(dx * dx + dy * dy));
			safePos.x += dx * 550.0f / len; safePos.y += dy * 550.0f / len;
			Region3D extent; TheTerrainLogic->getExtent(&extent);
			safePos.x = min(extent.hi.x - 50.0f, max(extent.lo.x + 50.0f, safePos.x));
			safePos.y = min(extent.hi.y - 50.0f, max(extent.lo.y + 50.0f, safePos.y));
			ai->aiMoveToPosition(&safePos, CMD_FROM_AI);
		}
	}
	if (TheGlobalData->m_aiTrace && TheGameLogic->getFrame() % LOGICFRAMES_PER_SECOND == 0) printf("GX_EMERGENCY_TUNNEL %u %d %d %d %d\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), int(exit->getID()), int(covered), sent);
	m_strategy = storm ? "Tunnel strike at any cost" : covered ? "Evacuating airfield" : "Emergency tunnel strike";
	return TRUE;
}

void AIPlayer::wingSorties()
{
	const Bool own = raptorWing();
	const Bool formation = own || TheGameLogic->usesWingFormation();
	const Bool coordinated = own || TheGameLogic->usesWingCoordination();
	const Bool tactics = own || TheGameLogic->usesWingTactics();
	const Bool support = own || TheGameLogic->usesWingSupport();
	const Bool routes = own || TheGameLogic->usesWingRoutes();
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	const Bool pulse = now % second == 0;
	if (TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES) && wingEmergency())
		return;
	if (m_wingPartner != INVALID_ID && now >= m_wingLaunch)
	{
		Object *partner = TheGameLogic->findObjectByID(m_wingPartner);
		Object *target = TheGameLogic->findObjectByID(m_wingTarget);
		if (wingFinished(partner) && partner->getControllingPlayer() == m_player && partner->getAI() && target &&
		    !target->isEffectivelyDead() && m_player->getRelationship(target->getTeam()) == ENEMIES &&
		    maverickKnowsAbout(target, m_player->getPlayerIndex()) &&
		    !TheGameLogic->isNoRushProtected(target, m_player))
			partner->getAI()->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		m_wingPartner = INVALID_ID;
	}
	const Bool volleys = TheGameLogic->followsAIRules(AI_RULES_MASS_STRIKES);
	if (volleys)
		launchDueRaptorPairs();
	followTunnelStrike();
	const Bool watching = m_wingScanTarget != INVALID_ID && now < m_wingScanUntil;
	if (!pulse)
		return;
	const auto stealthType = TheThingFactory->findTemplate("AirF_AmericaJetStealthFighter");
	const auto raptorType = TheThingFactory->findTemplate("AirF_AmericaJetRaptor");
	Int queued = 0, queuedStealth = 0;
	const Bool saving = TheGameLogic->isNoRushEconomyPhase() && !preparingArmy();
	Object *flight[32], *bomber = nullptr, *aa[64];
	Object *partial[32];
	Int partialCount = 0;
	const Bool smart = TheGameLogic->followsAIRules(AI_RULES_SMART_SORTIES);
	Object *raiders[32];
	Int raidCount = 0;
	Int ready = 0, fighters = 0, stealth = 0, fields = 0, guns = 0, orphaned = 0;
	Bool gla = FALSE, stealthGla = FALSE;
	// GeneralsX @tweak ClaudeCode 20/12/2026 Janis: the King Raptors' laser shoots down missiles, so the Air Force
	// General's wing only avoids guns that fire bullets or lasers.
	const Bool laserJets = TheGameLogic->followsAIRules(AI_RULES_FIELD_FIXES) && m_player->getSide() == "AmericaAirForceGeneral";
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || o->isContained() || o->isKindOf(KINDOF_PROJECTILE))
			continue;
		if (o->getControllingPlayer() != m_player)
		{
			if (m_player->getRelationship(o->getTeam()) == ENEMIES && maverickKnowsAbout(o, m_player->getPlayerIndex()))
			{
				gla |= o->getControllingPlayer()->getSide().startsWith("GLA");
				stealthGla |= o->getControllingPlayer()->getSide() == "GLAStealthGeneral";
				// Units seen heading into a tunnel, or a Sneak Attack exit, show that the tunnels hold an army.
				const Object *entering = o->getAI() ? o->getAI()->getEnterTarget() : nullptr;
				if ((entering && entering->getContain() && entering->getContain()->isTunnelContain()) ||
				    strstr(o->getTemplate()->getName().str(), "SneakAttack"))
					m_tunnelUseSeen = now;
				if (guns < 64 && !o->isKindOf(KINDOF_AIRCRAFT) && o->isKindOf(KINDOF_CAN_ATTACK) &&
				    maverickTemplateCanAttackAir(o->getTemplate()) && !(laserJets && maverickTemplateMissileAA(o->getTemplate())))
					aa[guns++] = o;
			}
			continue;
		}
		if (o->isKindOf(KINDOF_FS_AIRFIELD) && wingFinished(o))
		{
			++fields;
			auto production = o->getProductionUpdateInterface();
			if (production && stealthType && raptorType)
			{
				queuedStealth += production->countUnitTypeInQueue(stealthType);
				queued += production->countUnitTypeInQueue(raptorType);
			}
		}
		if (!o->isKindOf(KINDOF_AIRCRAFT) || !o->getAI())
			continue;
		const auto name = o->getTemplate()->getName();
		const Bool stealthJet = strstr(name.str(), "JetStealthFighter") != nullptr;
		if (!stealthJet && !strstr(name.str(), "JetRaptor"))
			continue;
		if (stealthJet)
			++stealth;
		else
			++fighters;
		auto ai = o->getAI();
		const Weapon *weapon = o->getCurrentWeapon();
		const Bool armed = weapon && weapon->getRemainingAmmo() > 0;
		Object *home = TheGameLogic->findObjectByID(o->getProducerID());
		if (!wingFinished(home))
		{
			++orphaned;
			if (!pulse || !o->isAirborneTarget())
				continue;
			// Empty jets use the engine's automatic diversion and low-fuel rules.
			// For armed jets, an Enter command reserves a slot before changing base.
			if (!armed)
				continue;
			for (Object *field = TheGameLogic->getFirstObject(); field; field = field->getNextObject())
			{
				if (!field->isKindOf(KINDOF_FS_AIRFIELD) || !wingFinished(field) ||
				    (field->getControllingPlayer() != m_player &&
				     m_player->getRelationship(field->getTeam()) != ALLIES))
					continue;
				ai->aiEnter(field, CMD_FROM_AI);
				if (o->getProducerID() == field->getID())
					break;
			}
			if (!wingFinished(TheGameLogic->findObjectByID(o->getProducerID())))
			{
				Coord3D safe = m_wingPocket;
				safe.x += ((now / (3 * second)) % 2 ? 210.0f : -210.0f);
				ai->aiMoveToPosition(&safe, CMD_FROM_AI);
			}
			continue;
		}
		if (m_routeTarget != INVALID_ID && (o->getID() == m_routeJet[0] || o->getID() == m_routeJet[1]))
			continue;
		if ((TheGameLogic->followsAIRules(AI_RULES_BUSTER_RESERVE) && !TheGameLogic->followsAIRules(AI_RULES_FAST_RAID_CREWS)) && now < m_busterReserveUntil && o->getID() == m_busterReserveJet)
			continue;
		if ((watching || m_wingTunnel != INVALID_ID) &&
		    (o->getID() == m_wingBomber || o->getID() == m_wingGuard[0] || o->getID() == m_wingGuard[1]))
			continue;
		if (tactics && raidCount < 32 && !stealthJet && armed && o->isAirborneTarget() &&
		    ai->getCurrentVictim() && (formation || ai->getCurrentVictim()->isKindOf(KINDOF_FS_AIRFIELD)))
			raiders[raidCount++] = o;
		if (support && armed && weapon->getRemainingAmmo() < static_cast<UnsignedInt>(weapon->getClipSize()))
		{
			if (pulse && o->isAirborneTarget() && ai->isIdle() && !ai->getCurrentVictim() && wingFinished(home))
			{
				// GeneralsX @feature Codex 20/12/2026 A partial load is useful for an opportunistic kill,
				// not a member of a coordinated strike calculated using full loads.
				const BodyModuleInterface *body = o->getBodyModule();
				if (smart && !stealthJet && partialCount < 32 && body && body->getHealth() >= 0.3f * body->getMaxHealth())
					partial[partialCount++] = o;
				else
					ai->aiEnter(home, CMD_FROM_AI);
			}
			else if (!smart && pulse && o->isAirborneTarget() && ai->isIdle() && wingFinished(home))
				ai->aiEnter(home, CMD_FROM_AI);
			continue;
		}
		// Wait for launch to complete. Moving grounded aircraft can otherwise
		// be reassigned before they report their first target.
		if (coordinated && !o->isAirborneTarget() && !ai->isIdle())
			continue;
		if (!armed || ai->isAttacking() || ai->getCurrentVictim() || o->getID() == m_wingPartner || waitsForVolley(o->getID()))
			continue;
		auto body = o->getBodyModule();
		// A jet parked on its airfield is repaired there: let it finish before the next sortie.
		if (body && TheGameLogic->followsAIRules(AI_RULES_MASSED_WING) && !o->isAirborneTarget() &&
		    body->getHealth() < body->getMaxHealth() * 0.7f)
			continue;
		if (body && body->getHealth() < body->getMaxHealth() * (smart ? 0.30f : (formation ? 0.87f : (isRushAI() ? 0.37f : 0.58f))))
		{
			if (pulse && o->isAirborneTarget())
				ai->aiEnter(home, CMD_FROM_AI);
			continue;
		}
		if (stealthJet)
		{
			if (!bomber || o->isAirborneTarget())
				bomber = o;
		}
		else if (ready < 32)
			flight[ready++] = o;
	}
	// The scan is held for the Bunker Buster strike on hidden tunnels, so only while that strike can fly.
	const UpgradeTemplate *bunkerBusters = TheUpgradeCenter->findUpgrade("Upgrade_AmericaBunkerBusters");
	if (stealthGla && (!TheGameLogic->followsAIRules(AI_RULES_MASS_STRIKES) ||
	                   (bomber && bunkerBusters && m_player->hasUpgradeComplete(bunkerBusters))))
		m_wingReserveUntil = now + 75 * second;
	if (pulse)
	{
		const UnsignedInt cash = m_player->getMoney()->countMoney();
		// Away from Hostile Dawn the ground army shares the budget: three airfields hold twelve Raptors.
		// Where the enemy starts close, two airfields: the rest goes to the ground army and the powers.
		// Where it starts far, the wing grows past twelve to twenty and more once the money is there.
		const Bool mix = own && TheGameLogic->followsAIRules(AI_RULES_AIR_FORCE_MIX);
		const Bool mixed = mix && wingNearestEnemy() < kMixedWingEnemyRange;
		const Int wide = fighters >= 11 && !saving ? (cash >= 18000 ? 6 : (cash > 4000 ? 5 : 3)) : 3;
		const Int goal = own ? (mixed ? 2 : (mix ? max(fields, wide) : 3)) :
		    max((fighters + stealth + 3) / 4, saving ? 3 : (cash >= 18000 ? 6 : (cash > 6500 ? 5 : 4)));
		if (orphaned || (fields < goal && cash >= 1300 && (fields < 2 || fighters >= fields * 2 || cash >= 4500)))
			queueRushStructure(KINDOF_FS_AIRFIELD, goal);
		if (now % (5 * second) == 0 && !orphaned && !own)
			wingSupply();
		gla = gla || rushHasKnownOpponent("GLA") || rushHasKnownOpponent("GLAStealthGeneral") ||
		      rushHasKnownOpponent("GLAToxinGeneral") || rushHasKnownOpponent("GLADemolitionGeneral");
		// Stealth Fighters only pay off against an army hidden in tunnels, and the Raptor wing comes first.
		const Bool tunnelArmy = !TheGameLogic->followsAIRules(AI_RULES_MASS_STRIKES) ||
		    (fighters >= 10 && m_tunnelUseSeen && now < m_tunnelUseSeen + 180 * second);
		const auto bunker = TheUpgradeCenter->findUpgrade("Upgrade_AmericaBunkerBusters");
		if (gla && tunnelArmy && fighters >= 4 && bunker && !m_player->hasUpgradeComplete(bunker) &&
		    !m_player->hasUpgradeInProduction(bunker) && cash >= 2000)
			buildUpgrade("Upgrade_AmericaBunkerBusters");
		const Int limit = saving ? (isRushAI() ? 8 : 6) : fields * 4;
		if (!orphaned && fighters + stealth + queued + queuedStealth < min(fields * 4, limit) &&
		    cash > (saving ? 2450u : 1000u))
		{
			const Bool wantStealth = gla && tunnelArmy && fighters >= 4 && stealth + queuedStealth < (fighters >= 11 ? 2 : 1);
			if (TheGlobalData->m_aiTrace && wantStealth)
				printf("GX_STEALTH %u %d %d\n", now, m_player->getPlayerIndex(), fighters);
			if (!wantStealth || !queueRushUnit("JetStealthFighter"))
				queueRushUnit("JetRaptor");
		}
	}
	// Reserve a single flight for a dogleg. Do not let patrol orders overwrite
	// the move or send one member of a pair in before the other reaches the turn.
	auto clearLeg = [&](const Coord3D &start, const Coord3D &end, const Object *victim) {
		for (Int i = 0; i < guns; ++i)
			if (aa[i] != victim && wingRouteUnsafe(start, end, *aa[i]->getPosition(), routes))
				return false;
		return guns < 64;
	};
	if (m_routeTarget != INVALID_ID)
	{
		Object *target = TheGameLogic->findObjectByID(m_routeTarget);
		Bool cancel = now >= m_routeDeadline || !target || target->isEffectivelyDead() || target->isContained() ||
		    m_player->getRelationship(target->getTeam()) != ENEMIES || !maverickKnowsAbout(target, m_player->getPlayerIndex()) ||
		    TheGameLogic->isNoRushProtected(target, m_player);
		Bool together = TRUE;
		for (auto id : m_routeJet)
		{
			if (id == INVALID_ID)
				continue;
			Object *jet = TheGameLogic->findObjectByID(id);
			if (!wingFinished(jet) || jet->getControllingPlayer() != m_player || !jet->getAI())
			{
				cancel = TRUE;
				break;
			}
			const Bool nearTurn = wingDist(*jet->getPosition(), m_routeTurn) < sqr(105.0f);
			together &= nearTurn;
			if (!cancel && !clearLeg(*jet->getPosition(), nearTurn ? *target->getPosition() : m_routeTurn, nearTurn ? target : nullptr))
				cancel = TRUE;
		}
		if (cancel || together)
		{
			for (auto &id : m_routeJet)
			{
				Object *jet = TheGameLogic->findObjectByID(id);
				if (wingFinished(jet) && jet->getControllingPlayer() == m_player && jet->getAI())
				{
					if (cancel)
						jet->getAI()->aiMoveToPosition(&m_wingPocket, CMD_FROM_AI);
					else
						jet->getAI()->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
				}
				id = INVALID_ID;
			}
			if (TheGlobalData->m_aiTrace)
				printf("GX_ROUTE %u %d %d %d\n", now, m_player->getPlayerIndex(), int(m_routeTarget), int(!cancel));
			m_routeTarget = INVALID_ID;
		}
	}
	// Visibility changes during the approach. Only use guns seen by this player,
	// and wait for the complete scan so object iteration order cannot hide them.
	for (Int i = 0; i < raidCount; ++i)
	{
		Object *jet = raiders[i];
		auto ai = jet->getAI();
		const Object *field = ai->getCurrentVictim();
		if (!field)
			continue;
		// GeneralsX @tweak Codex 20/12/2026 Do not chase fixed-wing planes, including support-power aircraft.
		if (smart && !wingEligibleTarget(field))
		{
			ai->aiMoveToPosition(&m_wingPocket, CMD_FROM_AI);
			continue;
		}
		// An interceptor can acquire a retreating jet after launch. Never
		// follow it back across the map through the opposing oil screen.
		if (routes && field->isKindOf(KINDOF_AIRCRAFT) &&
		    field->isAirborneTarget() && wingDist(m_wingPocket, *field->getPosition()) > sqr(1150.0f))
		{
			ai->aiMoveToPosition(&m_wingPocket, CMD_FROM_AI);
			continue;
		}
		for (Int j = 0; j < guns; ++j)
		{
			const Coord3D &gun = *aa[j]->getPosition();
			if (formation && (aa[j] == field || isVolleyTarget(aa[j]->getID()) ||
			                  !wingRouteUnsafe(*jet->getPosition(), *field->getPosition(), gun, routes)))
				continue;
			if (!formation && wingDist(gun, *field->getPosition()) > sqr(510.0f) &&
			    wingDist(gun, *jet->getPosition()) > sqr(390.0f))
				continue;
			if (TheGlobalData->m_aiTrace)
				printf("GX_ABORT %u %d %d %d %d\n", now, m_player->getPlayerIndex(), int(jet->getID()), int(field->getID()), int(aa[j]->getID()));
			if (TheGameLogic->followsAIRules(AI_RULES_GUN_MEMORY))
				rememberGun(aa[j], now);
			ai->aiEnter(TheGameLogic->findObjectByID(jet->getProducerID()), CMD_FROM_AI);
			if (field->isKindOf(KINDOF_FS_AIRFIELD))
			{
				m_openRunway = INVALID_ID;
				m_lastRaid = now;
			}
			break;
		}
	}
	// GeneralsX @feature Codex 20/12/2026 Evaluate remaining missiles against target health before rearming.
	for (Int i = 0; i < partialCount; ++i)
	{
		Object *jet = partial[i];
		Object *target = wingPartialTarget(jet, m_player, aa, guns, routes);
		if (target)
		{
			const UnsignedInt ammo = jet->getCurrentWeapon()->getRemainingAmmo();
			jet->getAI()->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_PARTIAL %u %d %d %d %u\n", now, m_player->getPlayerIndex(), int(jet->getID()),
				       int(target->getID()), ammo);
		}
		else
			jet->getAI()->aiEnter(TheGameLogic->findObjectByID(jet->getProducerID()), CMD_FROM_AI);
	}
	if (!ready)
		return;
	// Assemble over friendly airspace, including a safe forward rally if assigned.
	const Coord3D rally = wingRallyPoint();
	if (pulse)
	{
		for (Int i = 0; i <= ready; ++i)
		{
			Object *jet = i == ready ? bomber : flight[i];
			if (!jet || (!jet->getAI()->isIdle() && wingDist(*jet->getPosition(), rally) < sqr(formation ? 210.0f : 500.0f)))
				continue;
			Coord3D patrol = rally;
			patrol.x += ((now / (3 * second)) % 2 ? 110.0f : -110.0f);
			patrol.y += formation ? Real((i % 2) * 28 - 14) : Real((i % 4) * 28 - 42);
			jet->getAI()->aiMoveToPosition(&patrol, CMD_FROM_AI);
		}
	}
	if (now < m_wingNext || m_wingTunnel != INVALID_ID || m_wingPartner != INVALID_ID)
		return;
	// Count friendly fire missions once per sweep, including missiles that
	// are still travelling after their launch aircraft has turned home.
	ObjectID groundTargets[64];
	Int engaged = 0;
	ObjectID missions[128];
	Int missionCount = 0;
	for (Object *ally = TheGameLogic->getFirstObject(); ally && missionCount < 128; ally = ally->getNextObject())
	{
		if (ally->getControllingPlayer() != m_player && m_player->getRelationship(ally->getTeam()) != ALLIES)
			continue;
		if (tactics && engaged < 64 && ally->isKindOf(KINDOF_VEHICLE) && !ally->isKindOf(KINDOF_AIRCRAFT) &&
		    !ally->isEffectivelyDead() && !ally->isContained() && ally->getAI() && ally->getAI()->getCurrentVictim())
			groundTargets[engaged++] = ally->getAI()->getCurrentVictim()->getID();
		auto projectile = ally->getProjectileUpdateInterface();
		if (projectile)
		{
			const ObjectID victim = projectile->projectileTargetID();
			if (victim == INVALID_ID)
				continue;
			Object *launcher = TheGameLogic->findObjectByID(projectile->projectileGetLauncherID());
			if (!launcher || !launcher->isKindOf(KINDOF_AIRCRAFT) ||
			    (launcher->getAI() && launcher->getAI()->getCurrentVictim() &&
			     launcher->getAI()->getCurrentVictim()->getID() == victim))
				continue;
			missions[missionCount++] = victim;
		}
		else if (ally->isKindOf(KINDOF_AIRCRAFT) && ally->getAI() && ally->getAI()->getCurrentVictim())
			missions[missionCount++] = ally->getAI()->getCurrentVictim()->getID();
	}

	if (TheGameLogic->followsAIRules(AI_RULES_ALLY_BEACONS) && ready >= 2 && ThePlayerList)
	{
		Object *pinged = nullptr;
		Real nearest = sqr(160.0f);
		for (Object *beacon = TheGameLogic->getFirstObject(); beacon; beacon = beacon->getNextObject())
		{
			Player *owner = beacon->getControllingPlayer();
			if (!owner || owner == m_player || !owner->getPlayerTemplate() || !owner->getDefaultTeam() ||
			    m_player->getRelationship(owner->getDefaultTeam()) != ALLIES ||
			    beacon->getTemplate()->getName() != owner->getPlayerTemplate()->getBeaconTemplate())
				continue;
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				if (o->isEffectivelyDead() || o->isContained() || m_player->getRelationship(o->getTeam()) != ENEMIES ||
				    (!o->isKindOf(KINDOF_STRUCTURE) && !o->isKindOf(KINDOF_VEHICLE)) || o->isKindOf(KINDOF_AIRCRAFT) ||
				    !maverickKnowsAbout(o, m_player->getPlayerIndex()) ||
				    flight[0]->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, o, CMD_FROM_AI) < ATTACKRESULT_POSSIBLE_AFTER_MOVING)
					continue;
				const Real d = wingDist(*o->getPosition(), *beacon->getPosition());
				if (d < nearest) { nearest = d; pinged = o; }
			}
		}
		const Int need = pinged && pinged->isKindOf(KINDOF_STRUCTURE) ? 4 : 2;
		Int inbound = 0;
		for (Int j = 0; pinged && j < missionCount; ++j)
			inbound += missions[j] == pinged->getID();
		if (pinged && inbound < need)
		{
			const Int send = min(ready, need - inbound);
			for (Int i = 0; i < send; ++i)
				flight[i]->getAI()->aiAttackObject(pinged, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			if (TheGlobalData->m_aiTrace)
				printf("GX_BEACON_STRIKE %u %d %d %s %d\n", now, m_player->getPlayerIndex(), int(pinged->getID()),
				       pinged->getTemplate()->getName().str(), send);
			m_wingNext = now + 4 * second;
			m_strategy = "Ally's beacon";
			return;
		}
	}
	if (volleys && support && planRaptorVolley(flight, ready, aa, guns, missions, missionCount))
		return;

	wingTargetSortie(flight, ready, bomber, fighters, aa, guns, groundTargets, engaged, missions, missionCount, watching);
}
