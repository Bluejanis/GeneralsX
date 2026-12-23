// QAOnlineDriver.cpp /////////////////////////////////////////////////////////////////////////////
// GeneralsX @feature ClaudeCode 23/12/2026 Janis: a test driver for two PCs online. With GX_QA_ONLINE=host or join it
// presses the same buttons a player would: Online, Custom Match, Host or Join the lobby named GX_QA_LOBBY, Accept and
// Start, then the guest surrenders after GX_QA_MATCH_SECONDS, both leave the score screen and play GX_QA_ROUNDS
// matches in the lobby they come back to. Every few seconds it writes the lobby state to stderr as [GXQA] lines.
// Without GX_QA_ONLINE it does nothing.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/MessageStream.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Shell.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameNetwork/GeneralsOnline/NGMP_interfaces.h"
#include "GameNetwork/GeneralsOnline/NGMPGame.h"
#include "GameNetwork/GeneralsOnline/NetworkMesh.h"
#include "GameNetwork/GeneralsOnline/OnlineServices_LobbyInterface.h"

#include <chrono>
#include <cstdlib>
#include <string>

namespace
{
double qaNow()
{
	using namespace std::chrono;
	static const steady_clock::time_point start = steady_clock::now();
	return duration<double>(steady_clock::now() - start).count();
}

int qaEnvInt(const char *name, int fallback)
{
	const char *value = std::getenv(name);
	return value && *value ? std::atoi(value) : fallback;
}

GameWindow *qaWindow(const char *name)
{
	return TheWindowManager ? TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY(name)) : nullptr;
}

Bool qaClick(const char *name)
{
	GameWindow *button = qaWindow(name);
	if (!button || !(button->winGetStatus() & WIN_STATUS_ENABLED) || button->winIsHidden())
		return FALSE;
	TheWindowManager->winSendSystemMsg(button->winGetOwner(), GBM_SELECTED, (WindowMsgData)button, button->winGetWindowId());
	fprintf(stderr, "[GXQA] %.1f click %s\n", qaNow(), name);
	fflush(stderr);
	return TRUE;
}

Bool qaOn(const AsciiString &top, const char *screen)
{
	return strstr(top.str(), screen) != nullptr;
}

void qaLogLobby(const char *why)
{
	NGMPGame *game = TheNGMPGame;
	NGMP_OnlineServicesManager &services = NGMP_OnlineServicesManager::getInstance();
	NGMP_OnlineServices_LobbyInterface *lobby = NGMP_OnlineServicesManager::GetInterface<NGMP_OnlineServices_LobbyInterface>();
	fprintf(stderr, "[GXQA] %.1f state(%s) lobby=%lld owner=%d",
	        qaNow(), why, (long long)services.getCurrentLobbyId(), int(services.isLobbyOwner()));
	if (game)
		fprintf(stderr, " local=%d host=%d inProgress=%d agreed=%d rev=%u acks=%u",
		        game->getLocalSlotNum(), int(game->amIHost()), int(game->isGameInProgress()),
		        int(game->hasLobbyRulesAgreement()), game->qaRulesRevision(), unsigned(game->qaAckCount()));
	GameWindow *start = qaWindow("GameSpyGameOptionsMenu.wnd:ButtonStart");
	fprintf(stderr, " startButton=%d\n", start ? int((start->winGetStatus() & WIN_STATUS_ENABLED) && !start->winIsHidden()) : -1);
	for (Int i = 0; game && i < MAX_SLOTS; ++i)
	{
		NGMPGameSlot *slot = (NGMPGameSlot *)game->getSlot(i);
		if (!slot || !slot->isHuman())
			continue;
		const LobbyMemberEntry member = lobby ? lobby->GetRoomMemberFromIndex(i) : LobbyMemberEntry();
		fprintf(stderr, "[GXQA]   slot %d user=%lld accepted=%d map=%d | server: user=%lld ready=%d host=%d '%s'\n",
		        i, (long long)slot->m_userID, int(slot->isAccepted()), int(slot->hasMap()),
		        (long long)member.user_id, int(member.m_bIsReady), int(member.m_bIsHost), member.display_name.c_str());
	}
	if (NetworkMesh *mesh = NGMP_OnlineServicesManager::GetNetworkMesh())
	{
		std::lock_guard<std::recursive_mutex> lock(mesh->GetConnectionsMutex());
		for (auto &connection : mesh->GetAllConnections())
			fprintf(stderr, "[GXQA]   peer user=%lld state=%d handle=%u valid=%d\n", (long long)connection.first,
			        int(connection.second.GetState()), unsigned(connection.second.m_hSteamConnection),
			        int(connection.second.IsValid()));
	}
	fflush(stderr);
}
}

void GXQAOnlineUpdate()
{
	static const char *mode = std::getenv("GX_QA_ONLINE");
	if (!mode || !TheShell || !TheGameLogic)
		return;
	// Unbuffered, so that the log of a game that is killed or hangs is complete.
	static const int unbuffered = setvbuf(stderr, nullptr, _IONBF, 0);
	(void)unbuffered;
	static const Bool host = strcmp(mode, "host") == 0;
	static const std::string lobbyName = std::getenv("GX_QA_LOBBY") ? std::getenv("GX_QA_LOBBY") : "GXQA test";
	static const int rounds = qaEnvInt("GX_QA_ROUNDS", 2);
	static const int matchSeconds = qaEnvInt("GX_QA_MATCH_SECONDS", 25);

	static double lastAction = 0.0, lastLog = 0.0, screenSince = 0.0, gameSince = 0.0;
	static AsciiString lastTop;
	static Bool inMatch = FALSE, surrendered = FALSE, done = FALSE, stuckLogged = FALSE;
	static int matchesStarted = 0;
	static int64_t playedLobby = -1;

	const double now = qaNow();
	const AsciiString top = TheShell->top() ? TheShell->top()->getFilename() : AsciiString::TheEmptyString;
	const Bool playing = TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
	if (top.compareNoCase(lastTop) != 0)
	{
		fprintf(stderr, "[GXQA] %.1f screen %s -> %s\n", now, lastTop.str(), top.str());
		lastTop = top;
		screenSince = now;
		stuckLogged = FALSE;
		if (qaOn(top, "GameSpyGameOptionsMenu"))
			qaLogLobby("entered setup");
	}
	if (playing != inMatch)
	{
		inMatch = playing;
		if (playing)
		{
			++matchesStarted;
			surrendered = FALSE;
			gameSince = now;
			fprintf(stderr, "[GXQA] %.1f MATCH_START %d\n", now, matchesStarted);
		}
		else
			fprintf(stderr, "[GXQA] %.1f MATCH_END %d\n", now, matchesStarted);
		fflush(stderr);
	}
	if (now - lastAction < 2.0 || !TheShell->isAnimFinished())
		return;

	if (playing)
	{
		if (!host && !surrendered && !TheGameLogic->isLoadingMap() && now - gameSince >= matchSeconds)
		{
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_SELF_DESTRUCT);
			msg->appendBooleanArgument(TRUE);
			surrendered = TRUE;
			lastAction = now;
			fprintf(stderr, "[GXQA] %.1f surrender\n", now);
		}
		else if (surrendered && now - gameSince >= matchSeconds + 10)
		{
			// Defeated players stay to watch until they leave: what the quit menu's Exit button does.
			void destroyQuitMenu();
			ToggleQuitMenu();
			TheGameLogic->quit(FALSE);
			destroyQuitMenu();
			lastAction = now + 5.0;
			fprintf(stderr, "[GXQA] %.1f exit match\n", now);
		}
		return;
	}

	if (qaOn(top, "MainMenu.wnd"))
	{
		if (now - screenSince >= 5.0 && qaClick("MainMenu.wnd:ButtonOnline"))
			lastAction = now + 18.0;
	}
	else if (qaOn(top, "WOLWelcomeMenu.wnd"))
	{
		if (now - screenSince >= 3.0 && qaClick("WOLWelcomeMenu.wnd:ButtonCustomMatch"))
			lastAction = now + 8.0;
	}
	else if (qaOn(top, "WOLCustomLobby.wnd"))
	{
		if (matchesStarted >= rounds)
		{
			if (!done)
			{
				done = TRUE;
				fprintf(stderr, "[GXQA] %.1f QA_DONE %d matches\n", now, matchesStarted);
			}
			return;
		}
		if (now - screenSince < 4.0)
			return;
		if (host)
		{
			GameWindow *create = qaWindow("PopupHostGame.wnd:ButtonCreateGame");
			if (create && !create->winIsHidden())
			{
				GadgetTextEntrySetText(qaWindow("PopupHostGame.wnd:TextEntryGameName"), UnicodeString(std::wstring(lobbyName.begin(), lobbyName.end()).c_str()));
				if (qaClick("PopupHostGame.wnd:ButtonCreateGame"))
					lastAction = now + 10.0;
			}
			else if (qaClick("WOLCustomLobby.wnd:ButtonHost"))
				lastAction = now;
		}
		else
		{
			lastAction = now + 3.0;
			GameWindow *list = GetGameListBox();
			// The newest lobby of that name: the host makes a new one after each match.
			int64_t newest = -1;
			for (const auto &entry : NGMP_OnlineServicesManager::getInstance().getLobbies())
				if (entry.name.find(lobbyName) != std::string::npos && entry.id > newest && entry.id > playedLobby)
					newest = entry.id;
			for (const auto &entry : NGMP_OnlineServicesManager::getInstance().getLobbies())
			{
				fprintf(stderr, "[GXQA] %.1f lobby %lld '%s'\n", now, (long long)entry.id, entry.name.c_str());
				if (entry.id != newest || !list)
					continue;
				for (Int row = 0; row < GadgetListBoxGetNumEntries(list); ++row)
				{
					if ((int64_t)(intptr_t)GadgetListBoxGetItemData(list, row) != entry.id)
						continue;
					GadgetListBoxSetSelected(list, row);
					fprintf(stderr, "[GXQA] %.1f joining lobby %lld row %d\n", now, (long long)entry.id, row);
					if (qaClick("WOLCustomLobby.wnd:ButtonJoin"))
						lastAction = now + 10.0;
					return;
				}
			}
		}
	}
	else if (qaOn(top, "GameSpyGameOptionsMenu"))
	{
		playedLobby = max<int64_t>(playedLobby, NGMP_OnlineServicesManager::getInstance().getCurrentLobbyId());
		if (now - lastLog >= 3.0)
		{
			lastLog = now;
			qaLogLobby(done ? "done" : "setup");
		}
		if (matchesStarted >= rounds)
		{
			if (!done)
			{
				done = TRUE;
				fprintf(stderr, "[GXQA] %.1f QA_DONE %d matches\n", now, matchesStarted);
			}
			return;
		}
		if (!stuckLogged && now - screenSince >= 120.0)
		{
			stuckLogged = TRUE;
			fprintf(stderr, "[GXQA] %.1f QA_STUCK in setup before match %d\n", now, matchesStarted + 1);
			qaLogLobby("stuck");
		}
		NGMPGame *game = TheNGMPGame;
		if (!game || now - screenSince < 6.0)
			return;
		if (host)
		{
			Bool everyoneAccepted = TRUE;
			Int humans = 0;
			for (Int i = 0; i < MAX_SLOTS; ++i)
			{
				const GameSlot *slot = game->getConstSlot(i);
				if (slot && slot->isHuman())
				{
					++humans;
					everyoneAccepted = everyoneAccepted && (i == game->getLocalSlotNum() || slot->isAccepted());
				}
			}
			if (humans >= 2 && everyoneAccepted && game->hasLobbyRulesAgreement() &&
			    qaClick("GameSpyGameOptionsMenu.wnd:ButtonStart"))
				lastAction = now + 5.0;
		}
		else
		{
			const GameSlot *mine = game->getConstSlot(game->getLocalSlotNum());
			if (mine && !mine->isAccepted() && qaClick("GameSpyGameOptionsMenu.wnd:ButtonStart"))
				lastAction = now + 3.0;
		}
	}
	else if (qaOn(top, "ScoreScreen.wnd"))
	{
		if (now - screenSince >= 4.0 && qaClick("ScoreScreen.wnd:ButtonOk"))
			lastAction = now;
	}
}
