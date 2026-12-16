#include "structs.h"

#ifndef CONFIG_H
#define CONFIG_H

#define USER_PROFILE "USERPROFILE"

void load_config(Config *config);
BOOL get_configured_monitor_workspace_num(Config *config, size_t monitor_num,
                                          int *workspace_num);
BOOL get_configured_monitor_by_workspace_num(Config *config,
                                             size_t workspace_num,
                                             int *monitor_num);
BOOL get_configured__workspace_by_app_name(Config *config, char *app_name,
                                           int *workspace_num);

#endif