#include "reversepoll-dock.hpp"
#include "reversepoll-overlay.hpp"
#include "reversepoll-state.hpp"

#include <obs-module.h>
#include <obs-frontend-api.h>

#include <cstring>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("reversepoll_obs", "en-US")

static ReversePollDock* dock = nullptr;

bool obs_module_load(void)
{
    reversepoll_overlay_init();
    obs_register_source(&reversepoll_overlay_source);
    dock = new ReversePollDock;
    if (!obs_frontend_add_dock_by_id("reversepoll_questions", "ReversePoll", dock)) {
        delete dock;
        dock = nullptr;
        return false;
    }
    blog(LOG_INFO, "ReversePoll OBS plugin loaded");
    return true;
}

void obs_module_unload(void)
{
    obs_frontend_remove_dock("reversepoll_questions");
    dock = nullptr;
    blog(LOG_INFO, "ReversePoll OBS plugin unloaded");
}
