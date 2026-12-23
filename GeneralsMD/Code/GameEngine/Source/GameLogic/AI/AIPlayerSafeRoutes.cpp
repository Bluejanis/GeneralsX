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

// AIPlayerSafeRoutes.cpp ///////////////////////////////////////////////////////////////////////
// GeneralsX @feature ClaudeCode 19/12/2026 Janis: routes scored by the known guns along the way.
// A unit going home goes round the guns between it and home, and one pulling out of a fight leaves
// by the quietest way, not straight through the enemy. The ideas are GeneralsReforged's
// aiDetourWaypoint and aiRetreatFallbackPoint (GPL), here on our own threat map (rebuildInfluence).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/StealthDetectorUpdate.h"
#include "Common/ActionManager.h"

using namespace MaverickAI;

namespace
{
// One sample per cell of the threat map.
const Real ROUTE_STEP = 100.0f;
// Known stealth detectors weigh more than any gun for a unit that lives by staying unseen.
const Real DETECTOR_WEIGHT = 1000.0f;
const Real DETECTOR_REACH = 450.0f;
const Int MAX_EYES = 48;

struct Eyes
{
	Coord3D at[MAX_EYES];
	Int count = 0;
};

void gatherEyes(const Player *player, Eyes *eyes)
{
	const Int me = player->getPlayerIndex();
	// Dozers and workers carry a detector that finds only mines; before the stealth hunt they counted as eyes.
	const Bool mineOnlyKnown = TheGameLogic->followsAIRules(AI_RULES_STEALTH_HUNT);
	for (Object *o = TheGameLogic->getFirstObject(); o && eyes->count < MAX_EYES; o = o->getNextObject())
		if (!o->isEffectivelyDead() && player->getRelationship(o->getTeam()) == ENEMIES && maverickKnowsAbout(o, me) &&
		    maverickTemplateHasModule(o->getTemplate(), "StealthDetectorUpdate") && !(mineOnlyKnown && o->isKindOf(KINDOF_DOZER)))
			eyes->at[eyes->count++] = *o->getPosition();
}

// Without a map only the detectors count: guns cannot shoot what they cannot see.
Real threatAt(const AIInfluenceMap *map, const Eyes *eyes, Real x, Real y)
{
	Real sum = map ? map->enemyAt(x, y) : 0.0f;
	for (Int i = 0; eyes && i < eyes->count; ++i)
		if (sqr(x - eyes->at[i].x) + sqr(y - eyes->at[i].y) < sqr(DETECTOR_REACH))
			sum += DETECTOR_WEIGHT;
	return sum;
}

// The threat summed at every step of the straight walk, the end included and the start, where the
// walker already stands, not.
Real sumAlong(const AIInfluenceMap *map, const Eyes *eyes, const Coord3D &from, const Coord3D &to)
{
	const Real dx = to.x - from.x;
	const Real dy = to.y - from.y;
	const Int samples = Int(sqrtf(dx * dx + dy * dy) / ROUTE_STEP + 0.5f);
	Real sum = 0.0f;
	for (Int i = 1; i <= samples; ++i)
		sum += threatAt(map, eyes, from.x + dx * i / samples, from.y + dy * i / samples);
	return sum;
}

Bool onMap(const Coord3D &p)
{
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	return p.x > extent.lo.x + 50.0f && p.y > extent.lo.y + 50.0f && p.x < extent.hi.x - 50.0f && p.y < extent.hi.y - 50.0f;
}

Bool canWalk(const Object *unit, const Coord3D &from, const Coord3D &to)
{
	const AIUpdateInterface *ai = unit->getAI();
	return ai && TheAI->pathfinder()->clientSafeQuickDoesPathExist(ai->getLocomotorSet(), &from, &to);
}

Bool detourVia(const AIInfluenceMap *map, const Eyes *seen, const Object *unit, const Coord3D &to, Coord3D *way)
{
	const Coord3D &from = *unit->getPosition();
	const Real straight = sumAlong(map, seen, from, to);
	const Real dx = to.x - from.x;
	const Real dy = to.y - from.y;
	const Real length = sqrtf(dx * dx + dy * dy);
	const Int samples = Int(length / ROUTE_STEP + 0.5f);
	if (straight <= 0.0f || samples < 2)
		return FALSE;

	Int hottest = 1;
	Real hottestThreat = -1.0f;
	for (Int i = 1; i <= samples; ++i)
	{
		const Real threat = threatAt(map, seen, from.x + dx * i / samples, from.y + dy * i / samples);
		if (threat > hottestThreat)
		{
			hottest = i;
			hottestThreat = threat;
		}
	}
	const Real hotX = from.x + dx * hottest / samples;
	const Real hotY = from.y + dy * hottest / samples;
	static const Real kReach[] = { 3.0f, 6.0f, 9.0f, 12.0f };
	Bool found = FALSE;
	Real best = 0.0f;
	for (Real reach : kReach)
	{
		for (Int side = 1; side >= -1; side -= 2)
		{
			Coord3D at = {hotX - dy / length * side * reach * ROUTE_STEP, hotY + dx / length * side * reach * ROUTE_STEP, 0.0f};
			if (!onMap(at))
				continue;
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			const Real threat = sumAlong(map, seen, from, at) + sumAlong(map, seen, at, to);
			if ((found && threat >= best) || threat >= 0.5f * straight || !canWalk(unit, from, at) || !canWalk(unit, at, to))
				continue;
			found = TRUE;
			best = threat;
			*way = at;
		}
	}
	return found;
}
}

Real AIPlayer::threatAlong(const Coord3D &from, const Coord3D &to, Bool detectors) const
{
	Eyes eyes;
	if (detectors)
		gatherEyes(m_player, &eyes);
	return sumAlong(&m_influence, detectors ? &eyes : nullptr, from, to);
}

// A waypoint off the straight walk to 'to' that goes round the worst of it: spots square to the line's
// hottest point, 3 to 12 steps to either side. The one whose two legs sum the least is taken when that
// is under half the straight walk. The pathfinder knows nothing of the threat, so this is all the going round.
Bool AIPlayer::detourWaypoint(const Object *unit, const Coord3D &to, Bool detectors, Coord3D *way) const
{
	Eyes eyes;
	if (detectors)
		gatherEyes(m_player, &eyes);
	return detourVia(&m_influence, detectors ? &eyes : nullptr, unit, to, way);
}

// Where a unit pulling out stops: the first spot on its way home, or 45 or 90 degrees off it, with no
// known gun on it or one step further. Of those ways the one with the least threat along it, and of two
// about as quiet the one out sooner. FALSE when no way is out before it would have walked home.
Bool AIPlayer::fallbackPoint(const Object *unit, const Coord3D &home, Coord3D *out) const
{
	const Coord3D &from = *unit->getPosition();
	const Real dx = home.x - from.x;
	const Real dy = home.y - from.y;
	const Real homeDist = sqrtf(dx * dx + dy * dy);
	if (homeDist < 2.0f * ROUTE_STEP)
		return FALSE;
	const Real hx = dx / homeDist;
	const Real hy = dy / homeDist;
	const Real r = 0.70710678f;
	const Real ways[5][2] = { { hx, hy }, { r * (hx - hy), r * (hx + hy) }, { r * (hx + hy), r * (hy - hx) }, { -hy, hx }, { hy, -hx } };
	Int best = -1;
	Real bestWalk = 0.0f;
	Real bestThreat = 0.0f;
	for (Int w = 0; w < 5; ++w)
	{
		Real walk = -1.0f;
		for (Real along = ROUTE_STEP; along + ROUTE_STEP < homeDist; along += ROUTE_STEP)
		{
			const Coord3D next = {from.x + ways[w][0] * (along + ROUTE_STEP), from.y + ways[w][1] * (along + ROUTE_STEP), 0.0f};
			if (!onMap(next))
				break;
			if (m_influence.enemyAt(from.x + ways[w][0] * along, from.y + ways[w][1] * along) <= 0.0f && m_influence.enemyAt(next.x, next.y) <= 0.0f)
			{
				walk = along + ROUTE_STEP;
				break;
			}
		}
		if (walk < 0.0f)
			continue;
		Coord3D end = {from.x + ways[w][0] * walk, from.y + ways[w][1] * walk, 0.0f};
		end.z = TheTerrainLogic->getGroundHeight(end.x, end.y);
		if (!canWalk(unit, from, end))
			continue;
		const Real threat = sumAlong(&m_influence, nullptr, from, end);
		const Bool quieter = threat < 0.9f * bestThreat;
		const Bool asQuietAndSooner = 0.9f * threat <= bestThreat && walk + ROUTE_STEP < bestWalk;
		if (best < 0 || quieter || asQuietAndSooner)
		{
			best = w;
			bestWalk = walk;
			bestThreat = threat;
			*out = end;
		}
	}
	return best >= 0;
}

// A move that goes round the known guns when there is a much quieter way; the plain move otherwise.
void AIPlayer::routeMove(Object *unit, const Coord3D &to)
{
	Coord3D way;
	if (TheGameLogic->followsAIRules(AI_RULES_SAFE_ROUTES) && detourWaypoint(unit, to, FALSE, &way))
	{
		unit->getAI()->aiMoveToPosition(&way, CMD_FROM_AI);
		if (TheGlobalData->m_aiTrace)
			printf("GX_DETOUR %u %d %d %s %.0f %.0f\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), int(unit->getID()),
			       unit->getTemplate()->getName().str(), way.x, way.y);
		return;
	}
	unit->getAI()->aiMoveToPosition(&to, CMD_FROM_AI);
	// Traced from the rules before this one on, to compare retreats with and without detours; older rules
	// keep their traces as they were, so old and new builds can be compared line by line.
	if (TheGlobalData->m_aiTrace && TheGameLogic->followsAIRules(AI_RULES_HIJACK_DOZERS))
		printf("GX_HOMEWARD %u %d %d %s\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), int(unit->getID()), unit->getTemplate()->getName().str());
}

// GeneralsX @feature ClaudeCode 20/12/2026 Janis: Jarmen Kell and the Stealth General's Hijacker stay hidden on the
// move, so only a stealth detector can give them away. Kell walks up to his prize round the detectors.

// A unit that stays stealthed while it walks.
Bool AIPlayer::movesUnseen(const Object *unit)
{
	const StealthUpdate *stealth = unit->getStealth();
	return stealth && !(stealth->getStealthLevel() & STEALTH_NOT_WHILE_MOVING);
}

Bool AIPlayer::detectorNear(const Coord3D &at, Real radius) const
{
	Eyes eyes;
	gatherEyes(m_player, &eyes);
	for (Int i = 0; i < eyes.count; ++i)
		if (wingDist(eyes.at[i], at) < sqr(radius))
			return TRUE;
	return FALSE;
}

// Sends the unit to a waypoint round the known detectors and guns between it and 'to' when one is much
// quieter; FALSE when the straight way is as good, and the caller gives its own order.
Bool AIPlayer::sneakTo(Object *unit, const Coord3D &to)
{
	Eyes eyes;
	gatherEyes(m_player, &eyes);
	Coord3D way;
	if (!detourVia(nullptr, &eyes, unit, to, &way))
		return FALSE;
	unit->getAI()->aiMoveToPosition(&way, CMD_FROM_AI);
	if (TheGlobalData->m_aiTrace)
		printf("GX_SNEAK %u %d %d %s %.0f %.0f\n", TheGameLogic->getFrame(), m_player->getPlayerIndex(), int(unit->getID()),
		       unit->getTemplate()->getName().str(), way.x, way.y);
	return TRUE;
}


namespace
{
// A path may curve around terrain even when its straight chord is clear.
// Reject every entry into a known hazard circle, except a leg leaving a
// circle the unit is already inside.
struct RouteCircle { Coord3D center; Real radius; };
Bool clearRouteLeg(const Coord3D &a,const Coord3D &b,const std::vector<RouteCircle> &circles)
{
	const Real dx=b.x-a.x,dy=b.y-a.y,len=dx*dx+dy*dy;
	for (const RouteCircle &c:circles)
	{
		const Real vx=c.center.x-a.x,vy=c.center.y-a.y,dot=vx*dx+vy*dy;
		const Real t=len>0 ? max(0.0f,min(1.0f,dot/len)) : 0.0f;
		if (sqr(vx-t*dx)+sqr(vy-t*dy)>=sqr(c.radius)) continue;
		if (wingDist(a,c.center)<sqr(c.radius) && dot<=0 && wingDist(b,c.center)>wingDist(a,c.center)) continue;
		return FALSE;
	}
	return TRUE;
}
Bool clearGroundRoute(const Object *unit,const Coord3D &from,const Coord3D &to,
                      const std::vector<RouteCircle> &circles,Real *length=nullptr)
{
	if (!onMap(to) || !canWalk(unit,from,to)) return FALSE;
	Path *path=TheAI->pathfinder()->findGroundPath(&from,&to,unit->isKindOf(KINDOF_INFANTRY)?1:2,FALSE);
	if (!path) return FALSE;
	Bool clear=path->getLastNode() && wingDist(*path->getLastNode()->getPosition(),to)<sqr(100.0f);
	Coord3D at=from;
	Real total=0;
	for (PathNode *n=path->getFirstNode();n && clear;n=n->getNextOptimized())
	{
		const Coord3D next=*n->getPosition();
		clear=clearRouteLeg(at,next,circles);
		total+=WWMath::Sqrtf(wingDist(at,next));
		at=next;
	}
	deleteInstance(path);
	clear=clear && clearRouteLeg(at,to,circles);
	if (length) *length=total+WWMath::Sqrtf(wingDist(at,to));
	return clear;
}
// A detector circle is not a terrain obstacle in the stock pathfinder. Test
// both real ground legs through a waypoint outside the circle, not just the
// intersection of straight lines. A short capture commitment may instead be
// accepted if the real path has very little exposure.
Real exposedLeg(const Coord3D &a,const Coord3D &b,const std::vector<RouteCircle> &circles)
{
	const Real dx=b.x-a.x,dy=b.y-a.y,len=dx*dx+dy*dy;
	if (len<=0.0f) return 0.0f;
	const Real distance=WWMath::Sqrtf(len);
	Real total=0;
	for (const RouteCircle &c:circles)
	{
		const Real vx=c.center.x-a.x,vy=c.center.y-a.y;
		const Real t=(vx*dx+vy*dy)/len;
		const Real h2=sqr(vx-t*dx)+sqr(vy-t*dy);
		if (h2>=sqr(c.radius)) continue;
		const Real span=WWMath::Sqrtf(max(0.0f,sqr(c.radius)-h2))/distance;
		total+=distance*max(0.0f,min(1.0f,t+span)-max(0.0f,t-span));
	}
	return total;
}
Bool limitedExposureRoute(const Object *unit,const Coord3D &from,const Coord3D &to,
                          const Coord3D &contact,const std::vector<RouteCircle> &circles,Real *exposure)
{
	if (!onMap(to) || !canWalk(unit,from,to)) return FALSE;
	Path *path=TheAI->pathfinder()->findGroundPath(&from,&to,1,FALSE);
	if (!path) return FALSE;
	Bool reached=path->getLastNode() && wingDist(*path->getLastNode()->getPosition(),to)<sqr(75.0f);
	Coord3D at=from;
	Real length=0,risk=0;
	for (PathNode *n=path->getFirstNode();n && reached;n=n->getNextOptimized())
	{
		const Coord3D next=*n->getPosition();
		length+=WWMath::Sqrtf(wingDist(at,next));risk+=exposedLeg(at,next,circles);at=next;
	}
	deleteInstance(path);
	length+=WWMath::Sqrtf(wingDist(at,to))+WWMath::Sqrtf(wingDist(to,contact));
	risk+=exposedLeg(at,to,circles)+exposedLeg(to,contact,circles);
	*exposure=risk;
	return reached && length<=240.0f && risk<=90.0f;
}
Bool detectorFlank(Object *unit,const Coord3D &from,const Coord3D &to,
                   const std::vector<RouteCircle> &circles,Coord3D *way,Real *costOut)
{
	if (circles.empty() || !onMap(to)) return FALSE;
	for (const RouteCircle &c:circles) if (wingDist(to,c.center)<sqr(c.radius)) return FALSE;
	struct Way { Coord3D point; Real bound; };
	std::vector<Way> candidates;
	for (const RouteCircle &c:circles)
	{
		if (clearRouteLeg(from,to,{c}) && wingDist(from,c.center)>sqr(c.radius+350.0f)) continue;
		const Real heading=WWMath::Atan2f(to.y-c.center.y,to.x-c.center.x);
		for (Real scale:{1.4f,2.0f})
			for (Int j=0;j<12;++j)
			{
				const Real a=heading+2.0f*PI*j/12.0f,radius=c.radius*scale+35.0f;
				Coord3D p={c.center.x+radius*Cos(a),c.center.y+radius*Sin(a),0};
				if (!onMap(p)) continue;
				p.z=TheTerrainLogic->getGroundHeight(p.x,p.y);
				if (!TheAI->pathfinder()->adjustToPossibleDestination(unit,unit->getAI()->getLocomotorSet(),&p) ||
				    !onMap(p) || wingDist(p,from)<sqr(85.0f) || !clearRouteLeg(from,p,circles) || !clearRouteLeg(p,to,circles)) continue;
				candidates.push_back({p,WWMath::Sqrtf(wingDist(from,p))+WWMath::Sqrtf(wingDist(p,to))});
			}
	}
	std::stable_sort(candidates.begin(),candidates.end(),[](const Way &a,const Way &b){return a.bound<b.bound;});
	Real best=1.0e9f;
	Int probes=0;
	for (const Way &w:candidates)
	{
		if (w.bound>=best || probes++>=12) break;
		Real a=0,b=0;
		if (clearGroundRoute(unit,from,w.point,circles,&a) && clearGroundRoute(unit,w.point,to,circles,&b) && a+b<best)
		{best=a+b;*way=w.point;}
	}
	if (best==1.0e9f) return FALSE;
	*costOut=best;return TRUE;
}

}

Bool AIPlayer::safeSneakPath(const Object *unit,const Coord3D &from,const Coord3D &to) const
{
	Eyes eyes;
	gatherEyes(m_player,&eyes);
	std::vector<RouteCircle> circles;
	for (Int i=0;i<eyes.count;++i) circles.push_back({eyes.at[i],350.0f});
	return clearGroundRoute(unit,from,to,circles);
}

// GeneralsX @feature Codex 21/12/2026 Try an early walking stealth Hijacker
// instead of waiting for a War Factory and transport. Its route uses only
// explored information and actual infantry connectivity. A successful
// capture remains the responsibility of the normal engine enter behavior.
Bool AIPlayer::doOpeningHijack(Object *thief)
{
	AIUpdateInterface *ai=thief->getAI();
	if (!ai || !movesUnseen(thief) || thief->isContained()) return FALSE;
	const UnsignedInt now=TheGameLogic->getFrame();
	const Int me=m_player->getPlayerIndex();
	const Coord3D from=*thief->getPosition();
	const Bool priority=TheGameLogic->followsAIRules(AI_RULES_WALK_HIJACK_PRIORITY);
	const Bool expansion=TheGameLogic->followsAIRules(AI_RULES_HIJACK_EXPANSION);
	const Bool refined=TheGameLogic->followsAIRules(AI_RULES_RAID_CLEARANCE);
	const Bool reposition=TheGameLogic->followsAIRules(AI_RULES_HIJACK_REPOSITION);
	const Bool track=TheGameLogic->followsAIRules(AI_RULES_HIJACK_TRACK);
	const Bool scoutWait=TheGameLogic->followsAIRules(AI_RULES_HIJACK_SCOUT_WAIT);
	const Bool directional=TheGameLogic->followsAIRules(AI_RULES_HIJACK_DIRECTIONAL_SEARCH);
	const Bool alternate=TheGameLogic->followsAIRules(AI_RULES_HIJACK_ALT_APPROACH);
	const Bool precise=TheGameLogic->followsAIRules(AI_RULES_HIJACK_DETECTOR_ROUTE);
	const Bool fresh=TheGameLogic->followsAIRules(AI_RULES_HIJACK_FRESH_RECON);
	const Bool backOff=TheGameLogic->followsAIRules(AI_RULES_HIJACK_REVEALED_RETREAT);
	if (track && m_earlyFootTrackActor!=thief->getID())
	{
		m_earlyFootTrackActor=thief->getID();m_earlyFootTrackTarget=INVALID_ID;m_earlyFootSeenFrame=0;
	}
	if (priority && TheGlobalData->m_aiTrace && (now/(LOGICFRAMES_PER_SECOND))%5==0)
	{
		const Coord3D *dest=ai->getGoalPosition();
		printf("GX_FOOT_HIJACK_STATE %u %d %d %.0f %.0f %.0f %.0f %d %d\n",
		    now,me,int(thief->getID()),from.x,from.y,dest?dest->x:from.x,dest?dest->y:from.y,int(ai->isMoving()),int(ai->getEnterTarget()!=nullptr));
	}
	Eyes eyes;
	gatherEyes(m_player,&eyes);
	std::vector<RouteCircle> circles;
	if (!precise)
		for (Int i=0;i<eyes.count;++i) circles.push_back({eyes.at[i],350.0f});
	else
	{
		const NameKeyType key=TheNameKeyGenerator->nameToKey("StealthDetectorUpdate");
		for (Object *o=TheGameLogic->getFirstObject();o && circles.size()<MAX_EYES;o=o->getNextObject())
		{
			if (o->isEffectivelyDead() || m_player->getRelationship(o->getTeam())!=ENEMIES || !maverickKnowsAbout(o,me)) continue;
			const auto *module=static_cast<const StealthDetectorUpdate *>(o->findUpdateModule(key));
			if (!module) continue;
			const Real radius=module->detectionRadiusFor(thief);
			if (radius<=0.0f) continue;
			circles.push_back({*o->getPosition(),radius+10.0f});
			if (TheGlobalData->m_aiTrace && now% (5u*LOGICFRAMES_PER_SECOND)<LOGICFRAMES_PER_SECOND && wingDist(from,*o->getPosition())<sqr(radius+350.0f))
				printf("GX_FOOT_HIJACK_DETECTOR %u %d %d %d %.0f %.1f\n",now,me,int(thief->getID()),int(o->getID()),radius,WWMath::Sqrtf(wingDist(from,*o->getPosition())));
		}
	}
	// Stealthed Sentry Drones reveal the Hijacker without ever being seen. Its
	// owner does see that the Hijacker is revealed, so with an armed enemy in
	// sight it backs away for a few seconds and avoids that spot for a while.
	if (backOff)
	{
		if (m_earlyFootRevealActor!=thief->getID())
		{
			m_earlyFootRevealActor=thief->getID();m_earlyFootRetreatUntil=0;
			for (FootVisit &spot:m_earlyFootRevealed) spot={};
		}
		for (const FootVisit &spot:m_earlyFootRevealed)
			if (spot.frame && now-spot.frame<40u*LOGICFRAMES_PER_SECOND) circles.push_back({spot.point,260.0f});
		if (now<m_earlyFootRetreatUntil && wingDist(from,m_earlyFootGoal)>sqr(60.0f))
		{
			if (!ai->isMoving()) {ai->aiIdle(CMD_FROM_AI);ai->aiMoveToPosition(&m_earlyFootGoal,CMD_FROM_AI);}
			return TRUE;
		}
		const Object *grab=ai->getEnterTarget();
		const Bool grabbing=grab && wingDist(from,*grab->getPosition())<sqr(110.0f);
		const Object *threat=nullptr;Real threatDist=sqr(350.0f);
		if (thief->testStatus(OBJECT_STATUS_DETECTED) && !grabbing)
			for (Object *o=TheGameLogic->getFirstObject();o;o=o->getNextObject())
			{
				// A Spy Drone passing with nobody near is no reason to give up a capture.
				if (o->isEffectivelyDead() || !o->isKindOf(KINDOF_CAN_ATTACK) || o->isKindOf(KINDOF_DOZER) || o->isKindOf(KINDOF_HARVESTER) ||
				    m_player->getRelationship(o->getTeam())!=ENEMIES || !maverickKnowsAbout(o,me)) continue;
				const Real d=wingDist(from,*o->getPosition());
				if (d<threatDist) {threatDist=d;threat=o;}
			}
		if (threat)
		{
			FootVisit *oldest=&m_earlyFootRevealed[0];Bool known=FALSE;
			for (FootVisit &spot:m_earlyFootRevealed)
			{
				if (spot.frame && now-spot.frame<40u*LOGICFRAMES_PER_SECOND && wingDist(spot.point,from)<sqr(150.0f)) known=TRUE;
				if (spot.frame<oldest->frame) oldest=&spot;
			}
			if (!known) {oldest->point=from;oldest->frame=now;circles.push_back({from,260.0f});}
			const Real away=WWMath::Atan2f(from.y-threat->getPosition()->y,from.x-threat->getPosition()->x);
			for (Real turn:{0.0f,PI/4.0f,-PI/4.0f,PI/2.0f,-PI/2.0f})
			{
				Coord3D retreat={from.x+320.0f*Cos(away+turn),from.y+320.0f*Sin(away+turn),0};
				if (!onMap(retreat)) continue;
				retreat.z=TheTerrainLogic->getGroundHeight(retreat.x,retreat.y);
				const Coord3D wanted=retreat;
				if (!TheAI->pathfinder()->adjustToPossibleDestination(thief,ai->getLocomotorSet(),&retreat) ||
				    wingDist(retreat,wanted)>sqr(120.0f)) continue;
				ai->aiIdle(CMD_FROM_AI);ai->aiMoveToPosition(&retreat,CMD_FROM_AI);
				m_earlyFootGoal=retreat;m_earlyFootProgressPos=from;m_earlyFootProgressFrame=now;
				m_earlyFootRetreatUntil=now+8u*LOGICFRAMES_PER_SECOND;
				if (TheGlobalData->m_aiTrace)
					printf("GX_FOOT_HIJACK_REVEALED %u %d %d %.0f %.0f from %s to %.0f %.0f\n",now,me,int(thief->getID()),from.x,from.y,
					    threat->getTemplate()->getName().str(),retreat.x,retreat.y);
				return TRUE;
			}
		}
	}
	auto nearDetector=[&](const Coord3D &p) {
		for (const RouteCircle &c:circles) if (wingDist(p,c.center)<sqr(c.radius)) return TRUE;
		return FALSE;
	};
	if (fresh)
	{
		if (m_earlyFootReconActor!=thief->getID())
		{
			m_earlyFootReconActor=thief->getID();
			for (FootSiteMemory &site:m_earlyFootSites) site={};
			for (FootVisit &visit:m_earlyFootVisits) visit={};
		}
		// Remember actual reached goals, not merely attempted move orders.
		if (m_earlyFootProgressFrame && wingDist(from,m_earlyFootGoal)<sqr(95.0f))
		{
			FootVisit *oldest=&m_earlyFootVisits[0];Bool recorded=FALSE;
			for (FootVisit &v:m_earlyFootVisits)
			{
				if (v.frame && wingDist(v.point,from)<sqr(140.0f)) recorded=TRUE;
				if (v.frame<oldest->frame) oldest=&v;
			}
			if (!recorded) {oldest->point=from;oldest->frame=now;}
		}
		// Compare real construction percentages over consecutive visible
		// samples. An abandoned foundation isn't proof of a nearby builder.
		for (Object *o=TheGameLogic->getFirstObject();o;o=o->getNextObject())
		{
			if (o->isEffectivelyDead() || !o->isKindOf(KINDOF_STRUCTURE) ||
			    m_player->getRelationship(o->getTeam())!=ENEMIES || o->getShroudedStatus(me)>OBJECTSHROUD_PARTIAL_CLEAR ||
			    !maverickKnowsAbout(o,me) || !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION)) continue;
			FootSiteMemory *memory=&m_earlyFootSites[0];
			for (FootSiteMemory &site:m_earlyFootSites)
			{
				if (site.id==o->getID()) {memory=&site;break;}
				if (site.seen<memory->seen) memory=&site;
			}
			const Real percent=o->getConstructionPercent();
			if (memory->id!=o->getID()) { *memory={};memory->id=o->getID(); }
			else if (memory->seen && now-memory->seen<=3u*LOGICFRAMES_PER_SECOND && percent>memory->percent+0.1f) memory->progress=now;
			memory->percent=percent;memory->seen=now;
		}
	}
	auto activeSite=[&](ObjectID id) {
		for (const FootSiteMemory &m:m_earlyFootSites)
			if (m.id==id && m.seen==now && m.progress && now-m.progress<=7u*LOGICFRAMES_PER_SECOND) return TRUE;
		return FALSE;
	};
	auto recentVisitPenalty=[&](const Coord3D &p) {
		Real cost=0;
		for (const FootVisit &v:m_earlyFootVisits)
			if (v.frame && now-v.frame<45u*LOGICFRAMES_PER_SECOND && wingDist(p,v.point)<sqr(230.0f)) cost+=210.0f;
		return cost;
	};
	Object *best=nullptr,*blockedDozer=nullptr;
	Real bestRisk=0.0f;
	Real bestScore=-1.0e9f,blockedScore=-1.0e9f;
	for (Object *e=TheGameLogic->getFirstObject();e;e=e->getNextObject())
	{
		if (e->isEffectivelyDead() || !e->isKindOf(KINDOF_VEHICLE) || e->isKindOf(KINDOF_AIRCRAFT) ||
		    m_player->getRelationship(e->getTeam())!=ENEMIES) continue;
		const Bool dozer=e->isKindOf(KINDOF_DOZER), truck=e->isKindOf(KINDOF_HARVESTER);
		const Real d=WWMath::Sqrtf(wingDist(from,*e->getPosition()));
		auto trace = [&](const char *reason) {
			if (TheGlobalData->m_aiTrace && dozer && d<=1200.0f)
				printf("GX_FOOT_HIJACK_EVAL %u %d %d %d %.1f %s\n",now,me,int(thief->getID()),int(e->getID()),d,reason);
		};
		if (!maverickKnowsAbout(e,me)) {trace("hidden");continue;}
		if (!usefulHijackVehicle(e) || !TheActionManager->canHijackVehicle(thief,e,CMD_FROM_AI)) {trace("illegal");continue;}
		if (TheGameLogic->isNoRushProtected(e,m_player)) {trace("protected");continue;}
		if (d> (dozer?1200.0f:500.0f)) continue;
		// During this experiment seek construction vehicles specifically.
		// Other vehicles are a fallback only after reaching enemy territory.
		const Real value=(dozer?3500.0f:truck?1800.0f:1000.0f) - d +
		    (expansion && !dozer && e->isKindOf(KINDOF_CAN_ATTACK) ? min(700.0f,Real(e->getTemplate()->calcCostToBuild(e->getControllingPlayer()))*0.25f) : 0.0f);
		if (value<=bestScore) {trace("lower-priority");continue;}
		const Coord3D approach=maverickComputeOffsetToward(*e->getPosition(),from,35.0f);
		const Bool contactClear=clearRouteLeg(approach,*e->getPosition(),circles);
		const Bool pathClear=contactClear && clearGroundRoute(thief,from,approach,circles);
		Real risk=0.0f;
		if (!pathClear)
		{
			// The builder is worth more than the scout. Accept only a brief,
			// close visible Dozer commitment, never blind exposure for scouting.
			if (!(precise && dozer && d<=200.0f && limitedExposureRoute(thief,from,approach,*e->getPosition(),circles,&risk)))
			{
				trace(contactClear?"path":"hazard");
				if (alternate && dozer && (contactClear || precise) && value>blockedScore) {blockedDozer=e;blockedScore=value;}
				continue;
			}
		}
		trace("eligible");
		best=e; bestScore=value;bestRisk=risk;
	}
	auto observe = [&](Object *builder) {
		if (track && builder && builder->isKindOf(KINDOF_DOZER))
		{
			const Coord3D p=*builder->getPosition(); // caller selected only while visible
			Coord3D lead=p;
			if (m_earlyFootTrackTarget==builder->getID() && m_earlyFootSeenFrame && now>m_earlyFootSeenFrame &&
			    now-m_earlyFootSeenFrame<=2u*LOGICFRAMES_PER_SECOND)
			{
				const Real dx=p.x-m_earlyFootLastSeen.x,dy=p.y-m_earlyFootLastSeen.y;
				const Real d=WWMath::Sqrtf(dx*dx+dy*dy);
				if (d>1.0f)
				{
					const Real scale=min(220.0f/d,Real(3u*LOGICFRAMES_PER_SECOND)/Real(now-m_earlyFootSeenFrame));
					lead.x+=dx*scale;lead.y+=dy*scale;
				if (onMap(lead)) lead.z=TheTerrainLogic->getGroundHeight(lead.x,lead.y);
				else lead=p;
				}
			}
			m_earlyFootTrackTarget=builder->getID();m_earlyFootSeenFrame=now;
			m_earlyFootLastSeen=p;m_earlyFootTrackGoal=lead;
		}
	};
	// A cheap rejection at one approach tile need not mean the Dozer is
	// unreachable. Try other feet positions, snap them to valid destinations,
	// and verify both the route to the alternative and the final contact leg.
	if (alternate && blockedDozer && blockedScore>bestScore)
	{
		const Coord3D center=*blockedDozer->getPosition();
		const Real contactRadius=max(35.0f,blockedDozer->getGeometryInfo().getBoundingCircleRadius()+15.0f);
		struct Approach {Coord3D point; Real lowerBound;};
		std::vector<Approach> points;
		const Real theta=WWMath::Atan2f(from.y-center.y,from.x-center.x);
		for (Real radius:{contactRadius,contactRadius+65.0f,contactRadius+130.0f})
			for (Int j=0;j<8;++j)
			{
				const Real a=theta+2.0f*PI*j/8.0f;
				Coord3D p={center.x+radius*Cos(a),center.y+radius*Sin(a),0};
				if (!onMap(p)) continue;
				p.z=TheTerrainLogic->getGroundHeight(p.x,p.y);
				const Coord3D raw=p;
				if (!TheAI->pathfinder()->adjustToPossibleDestination(thief,ai->getLocomotorSet(),&p) ||
				    !onMap(p) || wingDist(p,raw)>sqr(90.0f) || !clearRouteLeg(p,center,circles)) continue;
				const Real remaining=WWMath::Sqrtf(wingDist(p,center));
				if (remaining<20.0f || remaining>contactRadius+155.0f) continue;
				points.push_back({p,WWMath::Sqrtf(wingDist(from,p))+remaining});
			}
		std::stable_sort(points.begin(),points.end(),[](const Approach &a,const Approach &b){return a.lowerBound<b.lowerBound;});
		Real bestCost=1.0e9f;
		Coord3D dest{};
		Int probes=0;
		for (const Approach &a:points)
		{
			if (a.lowerBound>=bestCost || probes++>=8) break;
			Real length=0;
			if (!clearGroundRoute(thief,from,a.point,circles,&length)) continue;
			// The contact tile must itself be valid and connected, rather than
			// merely a waypoint on the wrong side of a cliff or building.
			Coord3D contact=maverickComputeOffsetToward(center,a.point,contactRadius);
			const Coord3D raw=contact;
			if (!TheAI->pathfinder()->adjustToPossibleDestination(thief,ai->getLocomotorSet(),&contact) ||
				!onMap(contact) || wingDist(contact,raw)>sqr(45.0f) ||
				wingDist(contact,center)>sqr(contactRadius+45.0f) || !clearRouteLeg(contact,center,circles)) continue;
			Real onward=0;
			if (wingDist(a.point,contact)>sqr(25.0f) && !clearGroundRoute(thief,a.point,contact,circles,&onward)) continue;
			const Real cost=length+onward+WWMath::Sqrtf(wingDist(contact,center));
			if (cost<bestCost) {bestCost=cost;dest=a.point;}
		}
		if (bestCost<1.0e9f)
		{
			if (wingDist(from,dest)<sqr(50.0f) && wingDist(from,center)<sqr(contactRadius+50.0f)) best=blockedDozer;
			else if (wingDist(from,dest)>sqr(50.0f))
			{
				if (wingDist(from,m_earlyFootProgressPos)>sqr(50.0f))
					{m_earlyFootProgressPos=from;m_earlyFootProgressFrame=now;}
				const Coord3D *goal=ai->getGoalPosition();
				const Bool stalled=m_earlyFootProgressFrame && now-m_earlyFootProgressFrame>=5u*LOGICFRAMES_PER_SECOND;
				if (!stalled || wingDist(dest,m_earlyFootGoal)>sqr(90.0f))
				{
					observe(blockedDozer);
					if (ai->getEnterTarget() || !ai->isMoving() || !goal || wingDist(*goal,dest)>sqr(110.0f))
					{
						ai->aiIdle(CMD_FROM_AI);ai->aiMoveToPosition(&dest,CMD_FROM_AI);
						m_earlyFootGoal=dest;m_earlyFootProgressPos=from;m_earlyFootProgressFrame=now;
						if (TheGlobalData->m_aiTrace)
							printf("GX_FOOT_HIJACK_FLANK %u %d %d %d %.0f %.0f %.1f\n",now,me,int(thief->getID()),int(blockedDozer->getID()),dest.x,dest.y,bestCost);
					}
					return TRUE;
				}
			}
		}
		else if (precise)
		{
			Coord3D step{};Real cost=0;
			// Only try promising near-contact tiles, not every candidate on every tick.
			for (size_t j=0;j<points.size() && j<4;++j)
				if (detectorFlank(thief,from,points[j].point,circles,&step,&cost))
				{
					observe(blockedDozer);
					const Coord3D *goal=ai->getGoalPosition();
					if (!ai->isMoving() || ai->getEnterTarget() || !goal || wingDist(*goal,step)>sqr(90.0f))
					{
						ai->aiIdle(CMD_FROM_AI);ai->aiMoveToPosition(&step,CMD_FROM_AI);
						m_earlyFootGoal=step;m_earlyFootProgressPos=from;m_earlyFootProgressFrame=now;
						if (TheGlobalData->m_aiTrace) printf("GX_FOOT_HIJACK_DETOUR %u %d %d %d %.0f %.0f %.1f\n",now,me,int(thief->getID()),int(blockedDozer->getID()),step.x,step.y,cost);
					}
					return TRUE;
				}
			if (!best) observe(blockedDozer);
		}
		else if (!best) observe(blockedDozer); // keep the visible lead even when no route is found yet
	}
	if (best)
	{
		observe(best);
		if (ai->getEnterTarget()!=best)
		{
			ai->aiEnter(best,CMD_FROM_AI);
			if (precise && bestRisk>0.0f && TheGlobalData->m_aiTrace) printf("GX_FOOT_HIJACK_RISK %u %d %d %d %.1f\n",now,me,int(thief->getID()),int(best->getID()),bestRisk);
			if (TheGlobalData->m_aiTrace)
				printf("GX_FOOT_HIJACK_ATTEMPT %u %d %d %d %s\n",now,me,int(thief->getID()),int(best->getID()),best->getTemplate()->getName().str());
		}
		return TRUE;
	}
	// An AI move issued from inside AI_ENTER is a *temporary* state,
	// so the old enter target survives and reissues reset locomotion.
	// Explicitly leave the obsolete enter state before choosing a new walk.
	if (scoutWait && ai->getEnterTarget())
	{
		const ObjectID target=ai->getEnterTarget()->getID();
		ai->aiIdle(CMD_FROM_AI);
		if (TheGlobalData->m_aiTrace)
			printf("GX_FOOT_HIJACK_EXIT %u %d %d %d %d\n",now,me,int(thief->getID()),int(target),int(ai->getEnterTarget()==nullptr));
	}
	// A progressing visible construction is stronger evidence than an old
	// heading. Search the nearest accessible side of that site, not the
	// hidden builder or its internal orders. Preserve a fresh direct pursuit.
	if (fresh && (!m_earlyFootSeenFrame || now-m_earlyFootSeenFrame>=6u*LOGICFRAMES_PER_SECOND))
	{
		Real score=1.0e9f;Coord3D dest{};ObjectID siteID=INVALID_ID;
		for (const FootSiteMemory &memory:m_earlyFootSites)
		{
			if (!activeSite(memory.id)) continue;
			Object *site=TheGameLogic->findObjectByID(memory.id);
			if (!site || wingDist(from,*site->getPosition())>sqr(850.0f)) continue;
			const Coord3D center=*site->getPosition();
			const Real radius=site->getGeometryInfo().getMajorRadius()+80.0f;
			if (wingDist(from,center)<sqr(radius+55.0f)) continue;
			for (Int i=0;i<8;++i)
			{
				const Real a=2.0f*PI*i/8.0f;
				Coord3D p={center.x+radius*Cos(a),center.y+radius*Sin(a),0};
				if (!onMap(p) || wingDist(from,p)<sqr(90.0f)) continue;
				p.z=TheTerrainLogic->getGroundHeight(p.x,p.y);
				const Real value=WWMath::Sqrtf(wingDist(from,p))+recentVisitPenalty(p);
				if (value<score && clearGroundRoute(thief,from,p,circles)) {score=value;dest=p;siteID=memory.id;}
			}
		}
		if (siteID!=INVALID_ID)
		{
			const Coord3D *goal=ai->getGoalPosition();
			if (!ai->isMoving() || !goal || wingDist(*goal,dest)>sqr(95.0f))
			{
				ai->aiIdle(CMD_FROM_AI);ai->aiMoveToPosition(&dest,CMD_FROM_AI);
				m_earlyFootGoal=dest;m_earlyFootProgressPos=from;m_earlyFootProgressFrame=now;
				if (TheGlobalData->m_aiTrace) printf("GX_FOOT_HIJACK_FRESH_SITE %u %d %d %d %.0f %.0f\n",now,me,int(thief->getID()),int(siteID),dest.x,dest.y);
			}
			return TRUE;
		}
	}
	// Extend the search corridor from past observations only. Prefer a
	// reachable point further along the heading, then lateral alternatives
	// if terrain blocks the center. Stop once the time/distance budget is
	// exhausted instead of repeatedly going back to the last known point.
	if (directional && m_earlyFootTrackTarget!=INVALID_ID && m_earlyFootSeenFrame &&
	    now-m_earlyFootSeenFrame<24u*LOGICFRAMES_PER_SECOND)
	{
		const Coord3D last=m_earlyFootLastSeen,lead=m_earlyFootTrackGoal;
		const Real dx=lead.x-last.x,dy=lead.y-last.y;
		const Real len=WWMath::Sqrtf(dx*dx+dy*dy);
		if (len>=20.0f)
		{
			const Real ux=dx/len,uy=dy/len;
			const Real along=(from.x-last.x)*ux+(from.y-last.y)*uy;
			const Coord3D *goal=ai->getGoalPosition();
			if (wingDist(from,m_earlyFootProgressPos)>sqr(50.0f))
				{m_earlyFootProgressPos=from;m_earlyFootProgressFrame=now;}
			const Bool stalled=m_earlyFootProgressFrame && now-m_earlyFootProgressFrame>=5u*LOGICFRAMES_PER_SECOND;
			if (fresh && ai->isMoving() && goal && !stalled && wingDist(from,*goal)>sqr(65.0f))
			{
				const Real projected=(goal->x-last.x)*ux+(goal->y-last.y)*uy;
				const Real side=(goal->y-last.y)*ux-(goal->x-last.x)*uy;
				if (projected>along-25.0f && projected<=650.0f && projected>=0.0f && WWMath::Fabs(side)<=190.0f &&
				    wingDist(*goal,m_earlyFootGoal)<sqr(90.0f) && clearGroundRoute(thief,from,*goal,circles)) return TRUE;
			}
			const Real step=max(120.0f,len);
			for (Real dist:{step,min(600.0f,step*2.0f),min(600.0f,step*3.0f)})
			{
				if (dist<along+45.0f) continue;
				for (Real side:{0.0f,90.0f,-90.0f,170.0f,-170.0f})
				{
					Coord3D p={last.x+ux*dist-uy*side,last.y+uy*dist+ux*side,0};
					if (!onMap(p) || wingDist(from,p)<sqr(65.0f) ||
					    (stalled && wingDist(p,m_earlyFootGoal)<sqr(90.0f))) continue;
					p.z=TheTerrainLogic->getGroundHeight(p.x,p.y);
					if (!clearGroundRoute(thief,from,p,circles)) continue;
					if (!ai->isMoving() || !goal || wingDist(*goal,p)>sqr(85.0f))
					{
						ai->aiIdle(CMD_FROM_AI);ai->aiMoveToPosition(&p,CMD_FROM_AI);
						m_earlyFootGoal=p;m_earlyFootProgressPos=from;m_earlyFootProgressFrame=now;
						if (TheGlobalData->m_aiTrace)
							printf("GX_FOOT_HIJACK_DIRECTION %u %d %d %d %.0f %.0f %u %.0f %.0f\n",now,me,int(thief->getID()),int(m_earlyFootTrackTarget),p.x,p.y,now-m_earlyFootSeenFrame,dist,side);
					}
					return TRUE;
				}
			}
		}
	}
	// Follow last observed movement briefly, not the hidden object's current
	// position or goal. Only real visual contact permits a new enter order.
	if (track && m_earlyFootTrackTarget!=INVALID_ID && m_earlyFootSeenFrame &&
	    now-m_earlyFootSeenFrame<10u*LOGICFRAMES_PER_SECOND)
	{
		const Coord3D lead=m_earlyFootTrackGoal,last=m_earlyFootLastSeen;
		for (const Coord3D &p:{lead,last})
		{
			if (fresh && wingDist(from,last)>wingDist(p,last)+sqr(100.0f) &&
			    (from.x-last.x)*(lead.x-last.x)+(from.y-last.y)*(lead.y-last.y)>wingDist(last,lead)) continue;
			if (!clearGroundRoute(thief,from,p,circles)) continue;
			if (wingDist(from,p)<sqr(65.0f)) break;
			const Coord3D *goal=ai->getGoalPosition();
			if (ai->getEnterTarget() || !ai->isMoving() || !goal || wingDist(*goal,p)>sqr(80.0f))
			{
				ai->aiMoveToPosition(&p,CMD_FROM_AI);
				m_earlyFootGoal=p;m_earlyFootProgressPos=from;m_earlyFootProgressFrame=now;
				if (TheGlobalData->m_aiTrace)
					printf("GX_FOOT_HIJACK_TRACK %u %d %d %d %.0f %.0f %u\n",now,me,int(thief->getID()),int(m_earlyFootTrackTarget),p.x,p.y,now-m_earlyFootSeenFrame);
			}
			return TRUE;
		}
	}
	if (TheGlobalData->m_aiTrace && ai->getEnterTarget())
		printf("GX_FOOT_HIJACK_CANCEL %u %d %d %d no-eligible-target\n",now,me,int(thief->getID()),int(ai->getEnterTarget()->getID()));
	// Preserve a safe ongoing walk, but not an obsolete enter order.
	const Coord3D *goal=ai->getGoalPosition();
	Bool stuck=FALSE;
	if (priority && m_earlyFootProgressFrame)
	{
		if (wingDist(from,m_earlyFootProgressPos)>sqr(50.0f))
		{
			m_earlyFootProgressPos=from;
			m_earlyFootProgressFrame=now;
		}
		stuck=now-m_earlyFootProgressFrame>=5u*LOGICFRAMES_PER_SECOND;
	}
	if (ai->isMoving() && !ai->getEnterTarget() && goal && wingDist(from,*goal)>sqr(80.0f) &&
	    (!priority || (m_earlyFootProgressFrame && !stuck && wingDist(*goal,m_earlyFootGoal)<sqr(90.0f))) &&
	    clearGroundRoute(thief,from,*goal,circles)) return TRUE;
	struct Candidate { Coord3D point; Real score; ObjectID supply = INVALID_ID; ObjectID site = INVALID_ID; };
	auto vacantSupply = [&](const Object *s) {
		if (!s || s->isEffectivelyDead() || !s->isKindOf(KINDOF_SUPPLY_SOURCE)) return FALSE;
		for (Object *b=TheGameLogic->getFirstObject();b;b=b->getNextObject())
			if (!b->isEffectivelyDead() && b->isKindOf(KINDOF_FS_SUPPLY_CENTER) &&
			    (b->getControllingPlayer()==m_player || maverickKnowsAbout(b,me)) &&
			    wingDist(*b->getPosition(),*s->getPosition())<sqr(350.0f)) return FALSE;
		return TRUE;
	};
	// Waiting is deliberate only at a reachable, still-vacant expansion.
	if (expansion && m_earlyFootAmbushSupply!=INVALID_ID &&
	    wingDist(from,m_earlyFootAmbushPoint)<sqr(100.0f) &&
	    now<m_earlyFootAmbushUntil && vacantSupply(TheGameLogic->findObjectByID(m_earlyFootAmbushSupply)) &&
	    !nearDetector(from))
	{
		if (scoutWait) m_earlyFootAmbushUntil=min(m_earlyFootAmbushUntil,now+12u*LOGICFRAMES_PER_SECOND);
		if (ai->isMoving() || ai->getEnterTarget()) ai->aiIdle(CMD_FROM_AI);
		if (TheGlobalData->m_aiTrace && (now/LOGICFRAMES_PER_SECOND)%5==0)
			printf("GX_FOOT_AMBUSH_WAIT %u %d %d %d %.0f %.0f\n",now,me,int(thief->getID()),int(m_earlyFootAmbushSupply),from.x,from.y);
		return TRUE;
	}
	std::vector<Candidate> candidates;
	for (Int i=0;i<ThePlayerList->getPlayerCount();++i)
	{
		Player *p=ThePlayerList->getNthPlayer(i);
		Coord3D base;
		if (!p || p==m_player || !p->isPlayableSide() || !p->isPlayerActive() ||
		    m_player->getRelationship(p->getDefaultTeam())!=ENEMIES ||
		    !maverickStartPositionLoc(p->getMpStartIndex(),&base)) continue;
		if (expansion && (!scoutWait || m_earlyFootAmbushSupply==INVALID_ID || now<m_earlyFootAmbushUntil))
		{
			Object *primary=nullptr;
			Real closest=sqr(1200.0f);
			for (Object *s=TheGameLogic->getFirstObject();s;s=s->getNextObject())
				if (s->isKindOf(KINDOF_SUPPLY_SOURCE) && !s->isEffectivelyDead() &&
				    wingDist(*s->getPosition(),base)<closest)
				{ primary=s;closest=wingDist(*s->getPosition(),base); }
			for (Object *s=TheGameLogic->getFirstObject();s;s=s->getNextObject())
			{
				if (s==primary || !vacantSupply(s) || (s->getID()==m_earlyFootAmbushSupply && now>=m_earlyFootAmbushUntil) ||
				    (scoutWait && m_earlyFootAmbushSupply!=INVALID_ID && s->getID()!=m_earlyFootAmbushSupply) ||
				    wingDist(*s->getPosition(),base)>sqr(1350.0f) ||
				    wingDist(*s->getPosition(),base)>=wingDist(*s->getPosition(),m_baseCenter)) continue;
				const Coord3D center=*s->getPosition();
				if (refined)
				{
					// Do not camp the expansion of a different, possibly
					// vacant starting position on a multi-player map.
					Bool belongs=TRUE;
					for (Int start=0;start<MAX_PLAYER_COUNT;++start)
					{
						Coord3D other;
						if (start!=p->getMpStartIndex() && maverickStartPositionLoc(start,&other) &&
						    wingDist(center,other)<wingDist(center,base)) {belongs=FALSE;break;}
					}
					if (!belongs) continue;
				}
				for (Real offset : {180.0f,280.0f})
				{
					Coord3D point=maverickComputeOffsetToward(center,base,offset);
					point.z=TheTerrainLogic->getGroundHeight(point.x,point.y);
					if (!onMap(point) || nearDetector(point) ||
					    (stuck && wingDist(point,m_earlyFootGoal)<sqr(100.0f))) continue;
					const Real score=WWMath::Sqrtf(wingDist(from,point))-(refined?220.0f:310.0f);
					candidates.push_back({point,score,s->getID()});
				}
			}
		}
		// Newly visible unfinished sites are a useful lead even if their
		// builder is obscured. Never scout a site based on fogged state.
		if (scoutWait)
			for (Object *site=TheGameLogic->getFirstObject();site;site=site->getNextObject())
			{
				if (site->isEffectivelyDead() || site->getControllingPlayer()!=p || !site->isKindOf(KINDOF_STRUCTURE) ||
				    site->getShroudedStatus(me)>OBJECTSHROUD_PARTIAL_CLEAR || !maverickKnowsAbout(site,me) ||
				    !site->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION)) continue;
				const Coord3D center=*site->getPosition();
				const Real radius=site->getGeometryInfo().getMajorRadius()+80.0f;
				for (Int j=0;j<8;++j)
				{
					const Real a=2.0f*PI*j/8.0f;
					Coord3D point={center.x+radius*Cos(a),center.y+radius*Sin(a),0};
					if (!onMap(point) || wingDist(from,point)<sqr(100.0f) || wingDist(point,m_earlyFootGoal)<sqr(110.0f)) continue;
					point.z=TheTerrainLogic->getGroundHeight(point.x,point.y);
					const Real bonus=fresh?(activeSite(site->getID())?550.0f:150.0f):380.0f;
					candidates.push_back({point,WWMath::Sqrtf(wingDist(from,point))-bonus+(fresh?recentVisitPenalty(point):0.0f),INVALID_ID,site->getID()});
				}
			}
		for (Real radius:{200.0f,360.0f,550.0f,750.0f})
			for (Int j=0; j<(radius==200.0f && !scoutWait?0:8); ++j)
			{
				const Real a=2.0f*PI*j/8.0f;
				Coord3D point={base.x+radius*Cos(a),base.y+radius*Sin(a),0};
				if (!onMap(point) || wingDist(from,point)<sqr(180.0f) ||
				    (priority && stuck && wingDist(point,m_earlyFootGoal)<sqr(150.0f))) continue;
				point.z=TheTerrainLogic->getGroundHeight(point.x,point.y);
				const CellShroudStatus seen=ThePartitionManager->getShroudStatusForPlayer(me,&point);
				// Approach enemy construction early, then scout unobserved
				// peripheral locations rather than walking in a tiny circle.
				if (!refined && seen==CELLSHROUD_CLEAR && wingDist(from,base)<sqr(900.0f)) continue;
				Real score=WWMath::Sqrtf(wingDist(from,point))+0.65f*radius;
				if (seen==CELLSHROUD_SHROUDED) score-=180.0f;
				if (refined && seen==CELLSHROUD_CLEAR) score+=260.0f;
				if (scoutWait && wingDist(point,m_earlyFootGoal)<sqr(150.0f)) score+=600.0f;
				if (fresh)
				{
					// Prefer actual unexplored coverage over circling the same four
					// already-visited positions. Sample only the prospective vision area.
					const Real reach=min(180.0f,thief->getVisionRange()*0.65f);
					for (Coord3D sample:{point,Coord3D{point.x+reach,point.y,point.z},Coord3D{point.x-reach,point.y,point.z},Coord3D{point.x,point.y+reach,point.z},Coord3D{point.x,point.y-reach,point.z}})
						if (onMap(sample))
						{
							const CellShroudStatus status=ThePartitionManager->getShroudStatusForPlayer(me,&sample);
							if (status==CELLSHROUD_SHROUDED) score-=70.0f;
							else if (status!=CELLSHROUD_CLEAR) score-=25.0f;
						}
					score+=recentVisitPenalty(point);
				}
				candidates.push_back({point,score});
			}
	}
	std::stable_sort(candidates.begin(),candidates.end(),[](const Candidate &a,const Candidate &b){return a.score<b.score;});
	for (const Candidate &c:candidates)
		if (clearGroundRoute(thief,from,c.point,circles))
		{
			if (expansion && c.supply!=INVALID_ID)
			{
				if (!reposition || m_earlyFootAmbushSupply!=c.supply)
					m_earlyFootAmbushUntil=now+(refined?35u:45u)*LOGICFRAMES_PER_SECOND;
				m_earlyFootAmbushSupply=c.supply;
				m_earlyFootAmbushPoint=c.point;
				if (TheGlobalData->m_aiTrace) printf("GX_FOOT_AMBUSH_PLAN %u %d %d %d %.0f %.0f\n",now,me,int(thief->getID()),int(c.supply),c.point.x,c.point.y);
			}
			if (scoutWait && c.site!=INVALID_ID && TheGlobalData->m_aiTrace)
				printf("GX_FOOT_HIJACK_SITE %u %d %d %d %.0f %.0f\n",now,me,int(thief->getID()),int(c.site),c.point.x,c.point.y);
			ai->aiMoveToPosition(&c.point,CMD_FROM_AI);
			if (priority)
			{
				m_earlyFootGoal=c.point;
				m_earlyFootProgressPos=from;
				m_earlyFootProgressFrame=now;
			}
			if (TheGlobalData->m_aiTrace)
				printf("GX_FOOT_HIJACK_WALK %u %d %d %.0f %.0f\n",now,me,int(thief->getID()),c.point.x,c.point.y);
			return TRUE;
		}
	if (precise && !circles.empty())
	{
		for (size_t j=0;j<candidates.size() && j<4;++j)
		{
			const Candidate &c=candidates[j];Coord3D step{};Real cost=0;
			if (!detectorFlank(thief,from,c.point,circles,&step,&cost) || (stuck && wingDist(step,m_earlyFootGoal)<sqr(100.0f))) continue;
			ai->aiIdle(CMD_FROM_AI);ai->aiMoveToPosition(&step,CMD_FROM_AI);
			m_earlyFootGoal=step;m_earlyFootProgressPos=from;m_earlyFootProgressFrame=now;
			if (TheGlobalData->m_aiTrace) printf("GX_FOOT_HIJACK_DETOUR %u %d %d %d %.0f %.0f %.1f\n",now,me,int(thief->getID()),int(c.site),step.x,step.y,cost);
			return TRUE;
		}
	}
	if (priority)
	{
		// If the starting tile is blocked, seek an adjusted nearby *exit*
		// that itself has a safe path onward. The former unblock chose a
		// locally reachable-looking point without verifying onward access.
		if (expansion && (ownGround(from) || (reposition && stuck)) && (!m_earlyFootProgressFrame || stuck || ai->isIdle()))
		{
			Real bestCost=1.0e9f;
			Coord3D bestStep{};
			for (Real radius : {90.0f,170.0f,260.0f})
				for (Int j=0;j<8;++j)
				{
					const Real a=2.0f*PI*j/8.0f;
					Coord3D step={from.x+radius*Cos(a),from.y+radius*Sin(a),0};
					if (!onMap(step) || (!reposition && !ownGround(step))) continue;
					step.z=TheTerrainLogic->getGroundHeight(step.x,step.y);
					if (!TheAI->pathfinder()->adjustToPossibleDestination(thief,ai->getLocomotorSet(),&step) ||
					    wingDist(step,from)<sqr(60.0f) || (m_earlyFootProgressFrame && wingDist(step,m_earlyFootGoal)<sqr(80.0f)) ||
					    !clearRouteLeg(from,step,circles) || (!reposition && !ownGround(step))) continue;
					if (!TheAI->pathfinder()->clientSafeQuickDoesPathExistForUI(ai->getLocomotorSet(),&from,&step)) continue;
					if (reposition && !ownGround(from) && !clearGroundRoute(thief,from,step,circles)) continue;
					for (size_t k=0;k<candidates.size() && k<8;++k)
					{
						const Candidate &c=candidates[k];
						Real length=0;
						if (!clearGroundRoute(thief,step,c.point,circles,&length)) continue;
						const Real cost=length+WWMath::Sqrtf(wingDist(from,step))+0.2f*radius;
						if (cost<bestCost) { bestCost=cost;bestStep=step; }
					}
				}
			if (bestCost<1.0e9f)
			{
				ai->aiMoveToPosition(&bestStep,CMD_FROM_AI);
				m_earlyFootGoal=bestStep;m_earlyFootProgressPos=from;m_earlyFootProgressFrame=now;
				if (TheGlobalData->m_aiTrace) printf("GX_FOOT_HIJACK_UNBLOCK %u %d %d %.0f %.0f\n",now,me,int(thief->getID()),bestStep.x,bestStep.y);
				return TRUE;
			}
			if (TheGlobalData->m_aiTrace && (now/LOGICFRAMES_PER_SECOND)%5==0)
			{
				Int quick=0;
				for (const Candidate &c:candidates) quick+=canWalk(thief,from,c.point);
				printf("GX_FOOT_HIJACK_BLOCKED %u %d %d %d %d %d\n",now,me,int(thief->getID()),int(candidates.size()),quick,eyes.count);
			}
		}
		// A barracks footprint or a nearby detector may rule out all full
		// routes. First clear the footprint inside friendly territory.
		if (TheGameLogic->followsAIRules(AI_RULES_RAID_PROFILE) &&
		    !TheGameLogic->followsAIRules(AI_RULES_VALIDATED_RAID_PROFILE) && !m_earlyFootProgressFrame && ownGround(from))
		{
			Coord3D toward;
			if (hijackerLurkSpot(&toward))
			{
				Real best=1.0e9f;
				Coord3D step{};
				for (Real radius:{120.0f,200.0f})
					for (Int j=0;j<8;++j)
					{
						const Real a=2.0f*PI*j/8.0f;
						Coord3D point={from.x+radius*Cos(a),from.y+radius*Sin(a),0.0f};
						if (!onMap(point)||!ownGround(point)||!clearRouteLeg(from,point,circles)) continue;
						point.z=TheTerrainLogic->getGroundHeight(point.x,point.y);
						if (!TheAI->pathfinder()->adjustToPossibleDestination(thief,ai->getLocomotorSet(),&point)) continue;
						if (!clearRouteLeg(from,point,circles)||!ownGround(point)||wingDist(from,point)<sqr(60.0f)) continue;
						Bool free=TRUE;
						for (Object *b=TheGameLogic->getFirstObject();b;b=b->getNextObject())
							if (!b->isEffectivelyDead() && b->isKindOf(KINDOF_STRUCTURE) &&
							    wingDist(point,*b->getPosition())<sqr(b->getGeometryInfo().getBoundingCircleRadius()+20.0f))
								{ free=FALSE; break; }
						if (!free) continue;
						const Real score=WWMath::Sqrtf(wingDist(point,toward));
						if (score<best) { best=score;step=point; }
					}
				if (best<1.0e9f)
				{
					ai->aiMoveToPosition(&step,CMD_FROM_AI);
					m_earlyFootGoal=step;m_earlyFootProgressPos=from;m_earlyFootProgressFrame=now;
					if (TheGlobalData->m_aiTrace) printf("GX_FOOT_HIJACK_UNBLOCK %u %d %d %.0f %.0f\n",now,me,int(thief->getID()),step.x,step.y);
					return TRUE;
				}
			}
		}
		// Take a short clear step toward the enemy before replanning.
		Coord3D toward;
		if (hijackerLurkSpot(&toward))
		{
			Real best=1.0e9f;
			Coord3D step{};
			for (Real radius:{140.0f,260.0f})
				for (Int j=0;j<8;++j)
				{
					const Real a=2.0f*PI*j/8.0f;
					Coord3D point={from.x+radius*Cos(a),from.y+radius*Sin(a),0};
					if (!onMap(point) || (stuck && wingDist(point,m_earlyFootGoal)<sqr(100.0f))) continue;
					point.z=TheTerrainLogic->getGroundHeight(point.x,point.y);
					Real score=WWMath::Sqrtf(wingDist(point,toward))+0.2f*radius;
					if (score>=best || !clearGroundRoute(thief,from,point,circles)) continue;
					best=score;step=point;
				}
			if (best<1.0e9f && (best+40.0f<WWMath::Sqrtf(wingDist(from,toward)) || nearDetector(from)))
			{
				ai->aiMoveToPosition(&step,CMD_FROM_AI);
				m_earlyFootGoal=step;m_earlyFootProgressPos=from;m_earlyFootProgressFrame=now;
				if (TheGlobalData->m_aiTrace) printf("GX_FOOT_HIJACK_WALK %u %d %d %.0f %.0f\n",now,me,int(thief->getID()),step.x,step.y);
				return TRUE;
			}
		}
	}
	if (reposition && stuck && now-m_earlyFootProgressFrame>=12u*LOGICFRAMES_PER_SECOND)
	{
		Real best=1.0e9f;
		Coord3D step{};
		for (Real radius:{250.0f,400.0f})
			for (Int j=0;j<12;++j)
			{
				const Real a=2.0f*PI*j/12.0f;
				Coord3D p={from.x+radius*Cos(a),from.y+radius*Sin(a),0};
				if (!onMap(p) || wingDist(p,m_earlyFootGoal)<sqr(150.0f)) continue;
				p.z=TheTerrainLogic->getGroundHeight(p.x,p.y);
				if (ThePartitionManager->getShroudStatusForPlayer(me,&p)==CELLSHROUD_CLEAR ||
				    !clearGroundRoute(thief,from,p,circles)) continue;
				Real score=radius;
				for (const RouteCircle &c:circles) score+=300000.0f/max(1.0f,wingDist(p,c.center));
				if (score<best) {best=score;step=p;}
			}
		if (best<1.0e9f)
		{
			ai->aiMoveToPosition(&step,CMD_FROM_AI);
			m_earlyFootGoal=step;m_earlyFootProgressPos=from;m_earlyFootProgressFrame=now;
			if (TheGlobalData->m_aiTrace) printf("GX_FOOT_HIJACK_REPOSITION %u %d %d %.0f %.0f\n",now,me,int(thief->getID()),step.x,step.y);
			return TRUE;
		}
	}
	if (ai->isMoving() || ai->getEnterTarget()) ai->aiIdle(CMD_FROM_AI);
	return TRUE;
}

// GeneralsX @feature Codex 21/12/2026 Keep an isolated empty Technical
// out of static-defense range when it has no combat formation backing it.
// This does not block supported army attacks or dedicated occupied raids.
Bool AIPlayer::reservedTechnicalSafety(ObjectID id) const
{
	if (!TheGameLogic->followsAIRules(AI_RULES_RAID_PROFILE) || id==INVALID_ID) return FALSE;
	for (Int i=0;i<8;++i)
		if (m_techSafetyID[i]==id && TheGameLogic->getFrame()<m_techSafetyUntil[i]) return TRUE;
	return FALSE;
}

void AIPlayer::doTechnicalSafety()
{
	const UnsignedInt now=TheGameLogic->getFrame(),second=LOGICFRAMES_PER_SECOND;
	const Bool anyLight=TheGameLogic->followsAIRules(AI_RULES_LONE_UNIT_SAFETY);
	if (!TheGameLogic->followsAIRules(AI_RULES_FIELD_RAID_SAFETY) || !m_baseCenterSet ||
	    (!anyLight && !m_player->getSide().startsWith("GLA")) || now<180u*second ||
	    (now+11*m_player->getPlayerIndex())%second!=0) return;
	const Int me=m_player->getPlayerIndex();
	std::vector<RouteCircle> circles;
	for (Object *e=TheGameLogic->getFirstObject();e;e=e->getNextObject())
		if (!e->isEffectivelyDead() && e->isKindOf(KINDOF_FS_BASE_DEFENSE) &&
		    e->isKindOf(KINDOF_CAN_ATTACK) && m_player->getRelationship(e->getTeam())==ENEMIES && maverickKnowsAbout(e,me))
		{
			const Real reach=maverickGroundReach(e);
			if (reach>0.0f) circles.push_back({*e->getPosition(),reach+110.0f});
		}
	if (circles.empty()) return;
	for (Object *u=TheGameLogic->getFirstObject();u;u=u->getNextObject())
	{
		if (u->getControllingPlayer()!=m_player || u->isEffectivelyDead() || !u->getAI() || u->isContained() ||
		    !u->isKindOf(KINDOF_VEHICLE) || reservedDemoRaidUnit(u->getID()) ||
		    u->getID()==m_scoutID[0] || u->getID()==m_scoutID[1]) continue;
		if (!anyLight && (!strstr(u->getTemplate()->getName().str(),"VehicleTechnical") ||
		    !u->getContain() || u->getContain()->getContainCount()!=0)) continue;
		// A light vehicle of any side, an empty one when it carries others (the Combat Bike's rider is the bike's own).
		if (anyLight && (!u->isKindOf(KINDOF_CAN_ATTACK) || u->isKindOf(KINDOF_AIRCRAFT) || u->isKindOf(KINDOF_HARVESTER) ||
		    u->isKindOf(KINDOF_DOZER) || u->getBodyModule()->getMaxHealth()>=400.0f || isBlastTank(u->getID()) || movesUnseen(u) ||
		    (u->getContain() && u->getContain()->getContainCount()!=0 && !strstr(u->getTemplate()->getName().str(),"CombatBike")))) continue;
		const Coord3D from=*u->getPosition();
		AIUpdateInterface *ai=u->getAI();
		const Coord3D *goal=ai->getGoalPosition();
		Object *victim=ai->getCurrentVictim();
		if ((!goal || !ai->isMoving()) && victim) goal=victim->getPosition();
		Bool exposed=FALSE;
		for (const RouteCircle &c:circles) exposed |= wingDist(from,c.center)<sqr(c.radius);
		Bool unsafe=goal && !clearRouteLeg(from,*goal,circles);
		if (goal && ai->isMoving() && ai->getPath())
		{
			PathNode *closest=nullptr;
			Real dist=1.0e9f;
			for (PathNode *n=ai->getPath()->getFirstNode();n;n=n->getNextOptimized())
				if (wingDist(from,*n->getPosition())<dist) { closest=n; dist=wingDist(from,*n->getPosition()); }
			Coord3D at=from;
			unsafe=FALSE;
			for (PathNode *n=closest?closest->getNextOptimized():nullptr;n && !unsafe;n=n->getNextOptimized())
				{ unsafe=!clearRouteLeg(at,*n->getPosition(),circles); at=*n->getPosition(); }
			unsafe=unsafe || !clearRouteLeg(at,*goal,circles);
		}
		if (!unsafe && (!exposed || (goal && ai->isMoving()))) continue;
		Int company=0;
		for (Object *a=TheGameLogic->getFirstObject();a && company<3;a=a->getNextObject())
			if (a!=u && a->getControllingPlayer()==m_player && !a->isEffectivelyDead() && !a->isContained() &&
			    a->isKindOf(KINDOF_CAN_ATTACK) && a->isKindOf(KINDOF_VEHICLE) && !a->isKindOf(KINDOF_AIRCRAFT) &&
			    !a->isKindOf(KINDOF_HARVESTER) && wingDist(*a->getPosition(),from)<sqr(400.0f)) ++company;
		if (company>=3) continue;
		Real best=1.0e9f;
		Coord3D escape{};
		for (Real radius:{240.0f,420.0f,650.0f})
			for (Int j=0;j<12;++j)
			{
				const Real a=2.0f*PI*j/12.0f;
				Coord3D point={from.x+radius*Cos(a),from.y+radius*Sin(a),0};
				if (!onMap(point)) continue;
				Bool clear=TRUE;
				for (const RouteCircle &c:circles) if (wingDist(point,c.center)<sqr(c.radius)) { clear=FALSE; break; }
				if (!clear) continue;
				point.z=TheTerrainLogic->getGroundHeight(point.x,point.y);
				Real len=0;
				if (!clearGroundRoute(u,from,point,circles,&len)) continue;
				const Real score=len+0.40f*WWMath::Sqrtf(wingDist(point,m_baseCenter))+
				    0.15f*threatAlong(from,point,FALSE);
				if (score<best) { best=score; escape=point; }
			}
		if (best<1.0e9f)
		{
			ai->aiMoveToPosition(&escape,CMD_FROM_AI);
			if (TheGameLogic->followsAIRules(AI_RULES_RAID_PROFILE))
			{
				Int slot=-1;
				for (Int i=0;i<8;++i)
					if (m_techSafetyID[i]==u->getID()) { slot=i;break; }
					else if (slot<0 && now>=m_techSafetyUntil[i]) slot=i;
				if (slot>=0) { m_techSafetyID[slot]=u->getID();m_techSafetyUntil[slot]=now+8u*second; }
			}
			if (TheGlobalData->m_aiTrace)
				printf("GX_TECH_DEFENSE_AVOID %u %d %d %d %.0f %.0f\n",now,me,int(u->getID()),int(exposed),escape.x,escape.y);
		}
		else if (unsafe && !exposed) ai->aiIdle(CMD_FROM_AI);
	}
}

// GeneralsX @bugfix ClaudeCode 20/12/2026 Janis: a move to a building's centre, or past a cliff, has no way there,
// and the pathfinder ends the path at the closest ground in a straight line, which can be across a ridge from it.
// The units stood there for the rest of the match. They get the nearest spot they can reach instead.
void AIPlayer::fixUnreachableGoals()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_FIELD_FIXES))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if ((now + 23 * m_player->getPlayerIndex()) % (3 * LOGICFRAMES_PER_SECOND) != 0)
		return;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		AIUpdateInterface *ai = o->getAI();
		if (o->getControllingPlayer() != m_player || o->isEffectivelyDead() || o->isContained() || !ai ||
		    o->isKindOf(KINDOF_STRUCTURE) || o->isKindOf(KINDOF_AIRCRAFT) || ai->getCurrentVictim())
			continue;
		const StateID state = ai->getCurrentStateID();
		if (state != AI_MOVE_TO && state != AI_ATTACK_MOVE_TO)
			continue;
		const Coord3D *goal = ai->getGoalPosition();
		Path *path = ai->getPath();
		if (!goal || !path || !path->getLastNode() || ai->isPathAvailable(goal))
			continue;
		const Coord3D &end = *path->getLastNode()->getPosition();
		if (sqr(end.x - goal->x) + sqr(end.y - goal->y) < sqr(300.0f))
			continue;
		Coord3D reach = *goal;
		if (!TheAI->pathfinder()->adjustToPossibleDestination(o, ai->getLocomotorSet(), &reach) || !ai->isPathAvailable(&reach) ||
		    sqr(reach.x - goal->x) + sqr(reach.y - goal->y) >= sqr(end.x - goal->x) + sqr(end.y - goal->y))
			continue;
		if (TheGlobalData->m_aiTrace)
			printf("GX_REACH %u %d %d %s %.0f %.0f -> %.0f %.0f\n", now, m_player->getPlayerIndex(), int(o->getID()),
			       o->getTemplate()->getName().str(), goal->x, goal->y, reach.x, reach.y);
		if (state == AI_ATTACK_MOVE_TO)
			ai->aiAttackMoveToPosition(&reach, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		else
			ai->aiMoveToPosition(&reach, CMD_FROM_AI);
	}
}
