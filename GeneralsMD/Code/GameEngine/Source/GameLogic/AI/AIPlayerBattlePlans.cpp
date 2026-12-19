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

// AIPlayerBattlePlans.cpp //////////////////////////////////////////////////////////////////////
// GeneralsX @feature ClaudeCode 20/12/2026 Janis: every Strategy Center of ours, built or captured, runs
// Search and Destroy (range and sight). Before this the US AI never chose a battle plan at all. Tested
// against always Bombardment, always Hold the Line and a choice by situation as GeneralsReforged makes it
// (Hold the Line when the base is attacked, Bombardment against guns): Search and Destroy came out best,
// as Janis expected, and the switching lost the plan's bonus while it unpacked.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "MaverickAI.h"
#include "GameLogic/Module/BattlePlanUpdate.h"

using namespace MaverickAI;

void AIPlayer::doBattlePlans()
{
	if (!TheGameLogic->followsAIRules(AI_RULES_BATTLE_PLANS) || !m_baseCenterSet)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if ((now + 17 * m_player->getPlayerIndex()) % (5 * LOGICFRAMES_PER_SECOND) != 0 ||
	    m_player->getBattlePlansActiveSpecific(PLANSTATUS_SEARCHANDDESTROY))
		return;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_player || !o->isKindOf(KINDOF_FS_STRATEGY_CENTER) || o->isEffectivelyDead() ||
		    o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || o->testStatus(OBJECT_STATUS_SOLD))
			continue;
		const CommandSet *set = TheControlBar->findCommandSet(o->getCommandSetString());
		for (Int i = 0; set && i < MAX_COMMANDS_PER_SET; ++i)
		{
			const CommandButton *button = set->getCommandButton(i);
			if (button && button->getCommandType() == GUI_COMMAND_SPECIAL_POWER && button->getSpecialPowerTemplate() &&
			    button->getSpecialPowerTemplate()->getSpecialPowerType() == SPECIAL_CHANGE_BATTLE_PLANS &&
			    BitIsSet(button->getOptions(), OPTION_THREE))
			{
				o->doCommandButton(button, CMD_FROM_AI);
				if (TheGlobalData->m_aiTrace)
					printf("GX_BATTLE_PLAN %u %d %d search-and-destroy\n", now, m_player->getPlayerIndex(), int(o->getID()));
				return;
			}
		}
	}
}
