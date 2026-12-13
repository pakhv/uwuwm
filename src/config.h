#include "structs.h"

#ifndef CONFIG_H
#define CONFIG_H

void load_config(Config *config);
BOOL get_configured_monitor_workspace_num(Config *config, size_t monitor_num,
                                          size_t *workspace_num);
BOOL get_configured_monitor_by_workspace_num(Config *config,
                                             size_t workspace_num,
                                             int *monitor_num);

#endif