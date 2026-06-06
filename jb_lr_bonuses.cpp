#include "jb_lr_bonuses.h"
#include <random>
#include <cstdio>
#include <algorithm>

jb_lr_bonuses g_jb_lr_bonuses;
PLUGIN_EXPOSE(jb_lr_bonuses, g_jb_lr_bonuses);


// SYSTEM API`s
IVEngineServer2* engine = nullptr;
CGlobalVars* gpGlobals = nullptr;
CGameEntitySystem* g_pGameEntitySystem = nullptr;
CEntitySystem* g_pEntitySystem = nullptr;

// API
IUtilsApi* utils;
IPlayersApi* players_api;
IMenusApi* menus_api;
IJailbreakApi* jailbreak_api;


bool b_debug = true;

bool bNextDayIsFreeday;
int iMoney = -1;




std::map<std::string, std::string> phrases;

int iWaitingFreedaySlot = -1;

void LoadConfig() {
    KeyValues* config = new KeyValues("Config");
    const char* path = "addons/configs/Jailbreak/lr_bonuses.ini";
    if (!config->LoadFromFile(g_pFullFileSystem, path)) {
        utils->ErrorLog("%s Failed to load: %s", g_PLAPI->GetLogTag(), path);
        delete config;
        return;
    }

    bNextDayIsFreeday = config->GetBool("FreedayNextDay",true);
    iMoney = config->GetInt("MoneyValue",1000);

    delete config;
}

void LoadTranslations() {
    phrases.clear();
    KeyValues* g_kvPhrases = new KeyValues("Phrases");
    const char *pszPath = "addons/translations/jailbreak.phrases.txt";

    if (!g_kvPhrases->LoadFromFile(g_pFullFileSystem, pszPath))
    {
        utils->ErrorLog("%s Failed to load %s", g_PLAPI->GetLogTag(), pszPath);
        delete g_kvPhrases;
        return;
    }

    const char* language = utils->GetLanguage();

    for (KeyValues *pKey = g_kvPhrases->GetFirstTrueSubKey(); pKey; pKey = pKey->GetNextTrueSubKey()) {
        phrases[std::string(pKey->GetName())] = std::string(pKey->GetString(language));
    }
    delete g_kvPhrases;
}

const char* GetTranslation(const char* key) {
    auto it = phrases.find(key);
    if (it == phrases.end()) return key;
    else return it->second.c_str();
}

void PrintSlotPrefixed(int iSlot, const char* content) {
    if (!content || content[0] == '\0') return;
    char buf[512];
    g_SMAPI->Format(buf, sizeof(buf), "%s %s", GetTranslation("Prefix"), content);
    utils->PrintToChat(iSlot, "%s",buf);
}

CGameEntitySystem* GameEntitySystem() {
    return utils ? utils->GetCGameEntitySystem() : nullptr;
}

void GiveMoney(int iSlot){
    if (jailbreak_api->GetLRPrisoner() != iSlot) {
        menus_api->ClosePlayerMenu(iSlot);
        return;
    }
    auto pController = CCSPlayerController::FromSlot(iSlot);
    if (!pController || pController->GetTeam() != 2) return;
    auto pPawn = pController->GetPlayerPawn();
    if (!pPawn || !pPawn->IsAlive()) return;

    auto MoneyService = pController->m_pInGameMoneyServices.Get();
    if (MoneyService) {
        int val = MoneyService->m_iAccount.Get() + iMoney;
        MoneyService->m_iAccount.Set(val);
    }
    PrintSlotPrefixed(iSlot,GetTranslation("LR_YouChooseMoney"));
    jailbreak_api->ClearLR(iSlot);
    players_api->CommitSuicide(iSlot,false,false);
    menus_api->ClosePlayerMenu(iSlot);
    
}

void GiveFreeday(int iSlot) {
    if (jailbreak_api->GetLRPrisoner() != iSlot) {
        menus_api->ClosePlayerMenu(iSlot);
        return;
    }

    iWaitingFreedaySlot = iSlot;

    PrintSlotPrefixed(iSlot,GetTranslation("LR_YouChooseFreeday"));
    jailbreak_api->ClearLR(iSlot);
    players_api->CommitSuicide(iSlot,false,false);
    menus_api->ClosePlayerMenu(iSlot);

}

void StartupServer() {
    g_pGameEntitySystem = GameEntitySystem();
    g_pEntitySystem = utils->GetCEntitySystem();
    gpGlobals = utils->GetCGlobalVars();
    
}

bool jb_lr_bonuses::Load(PluginId id, ISmmAPI* ismm, char* error, size_t maxlen, bool late) {
    PLUGIN_SAVEVARS();

    GET_V_IFACE_CURRENT(GetEngineFactory, g_pCVar, ICvar, CVAR_INTERFACE_VERSION);
    GET_V_IFACE_ANY(GetEngineFactory, g_pSchemaSystem, ISchemaSystem, SCHEMASYSTEM_INTERFACE_VERSION);
    GET_V_IFACE_CURRENT(GetFileSystemFactory, g_pFullFileSystem, IFileSystem, FILESYSTEM_INTERFACE_VERSION);
    GET_V_IFACE_CURRENT(GetEngineFactory, engine, IVEngineServer2, SOURCE2ENGINETOSERVER_INTERFACE_VERSION);
    GET_V_IFACE_ANY(GetServerFactory, g_pSource2Server, ISource2Server, SOURCE2SERVER_INTERFACE_VERSION);
    GET_V_IFACE_ANY(GetServerFactory, g_pSource2GameClients, IServerGameClients, SOURCE2GAMECLIENTS_INTERFACE_VERSION);
    GET_V_IFACE_ANY(GetServerFactory, g_pSource2GameEntities, ISource2GameEntities, SOURCE2GAMEENTITIES_INTERFACE_VERSION);
    GET_V_IFACE_CURRENT(GetEngineFactory, g_pNetworkSystem, INetworkSystem, NETWORKSYSTEM_INTERFACE_VERSION);

    ConVar_Register(FCVAR_SERVER_CAN_EXECUTE | FCVAR_GAMEDLL);
    g_SMAPI->AddListener(this, this);

    return true;
}

void jb_lr_bonuses::AllPluginsLoaded() {
    int ret;
    utils = (IUtilsApi*)g_SMAPI->MetaFactory(Utils_INTERFACE, &ret, nullptr);
    if (ret == META_IFACE_FAILED) {
        META_CONPRINTF("%s | Missing UTILS plugin.\n", g_PLAPI->GetLogTag());
        engine->ServerCommand(("meta unload " + std::to_string(g_PLID)).c_str());
        return;
    }

    menus_api = (IMenusApi*)g_SMAPI->MetaFactory(Menus_INTERFACE, &ret, nullptr);
    if (ret == META_IFACE_FAILED) {
        META_CONPRINTF("%s | Missing UTILS plugin.\n", g_PLAPI->GetLogTag());
        engine->ServerCommand(("meta unload " + std::to_string(g_PLID)).c_str());
        return;
    }

    players_api = (IPlayersApi*)g_SMAPI->MetaFactory(PLAYERS_INTERFACE, &ret, nullptr);
    if (ret == META_IFACE_FAILED) {
        META_CONPRINTF("%s | Missing UTILS plugin.\n", g_PLAPI->GetLogTag());
        engine->ServerCommand(("meta unload " + std::to_string(g_PLID)).c_str());
        return;
    }

    jailbreak_api = (IJailbreakApi*)g_SMAPI->MetaFactory(JAILBREAK_INTERFACE, &ret, nullptr);
    if (ret == META_IFACE_FAILED) {
        META_CONPRINTF("%s | Missing Jailbreak Core plugin.\n", g_PLAPI->GetLogTag());
        engine->ServerCommand(("meta unload " + std::to_string(g_PLID)).c_str());
        return;
    }

    LoadConfig();
    LoadTranslations();



    utils->HookEvent(g_PLID,"round_start",[](const char* szName, IGameEvent* pEvent, bool bDontBroadcast){
        utils->NextFrame([]() {
            if (iWaitingFreedaySlot != -1) {
                auto pController = CCSPlayerController::FromSlot(iWaitingFreedaySlot);
                if (pController && pController->GetTeam() == 2) {
                    auto pPawn = pController->GetPlayerPawn();
                    if (pPawn && pPawn->IsAlive()) {
                        jailbreak_api->GivePrisonerFreeday(iWaitingFreedaySlot);
                    }
                }
                iWaitingFreedaySlot = -1;
            }
        });
    });

    utils->HookEvent(g_PLID,"player_disconnect",[](const char* szName, IGameEvent* pEvent, bool bDontBroadcast){
        auto iLeftSlot = pEvent->GetInt("userid");
        if (iLeftSlot == iWaitingFreedaySlot) iWaitingFreedaySlot = -1;
    });

    if (iMoney != -1)       jailbreak_api->RegisterLRFeature(g_PLID,"money",GetTranslation("LR_MoneyButton"),GiveMoney);
    if (bNextDayIsFreeday)  jailbreak_api->RegisterLRFeature(g_PLID,"freeday",GetTranslation("LR_FreedayButton"),GiveFreeday);

    utils->StartupServer(g_PLID, StartupServer);
}

bool jb_lr_bonuses::Unload(char* error, size_t maxlen) {
    jailbreak_api->ClearAllPluginHooks(g_PLID);
    utils->ClearAllHooks(g_PLID);
    ConVar_Unregister();
    return true;
}

const char* jb_lr_bonuses::GetAuthor() { return "niffox"; }
const char* jb_lr_bonuses::GetDate() { return __DATE__; }
const char* jb_lr_bonuses::GetDescription() { return "[JB] LR Bonuses"; }
const char* jb_lr_bonuses::GetLicense() { return "Private"; }
const char* jb_lr_bonuses::GetLogTag() { return "[JB] LR Bonuses"; }
const char* jb_lr_bonuses::GetName() { return "[JB] LR Bonuses"; }
const char* jb_lr_bonuses::GetURL() { return "https://t.me/niffox_2q"; }
const char* jb_lr_bonuses::GetVersion() { return "1.0.0"; }