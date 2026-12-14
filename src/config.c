#include "config.h"
#include "tomlc17.h"

void parse_workspaces(Config *config, toml_datum_t *workspaces);
void parse_ignored_apps(Config *config, toml_datum_t *ignored_apps_t);

void load_config(Config *config) {
  config->workspaces = malloc(sizeof(WorkspaceConfigsVector));
  INIT_VECTOR(config->workspaces)

  config->ignored_apps = malloc(sizeof(StrVector));
  INIT_VECTOR(config->ignored_apps)

  // TODO: config path
  toml_result_t config_t =
      toml_parse_file_ex("C:\\Users\\vboxuser\\projects\\uwuwm\\config.toml");
  if (!config_t.ok) {
    printf("Error parsing config: %s\n", config_t.errmsg);
    return;
  }

  toml_datum_t workspaces_t = toml_get(config_t.toptab, "workspace");

  if (workspaces_t.type == TOML_ARRAY) {
    parse_workspaces(config, &workspaces_t);
  }

  toml_datum_t ignored_apps_t =
      toml_seek(config_t.toptab, "ignored_apps.names");

  if (ignored_apps_t.type == TOML_ARRAY) {
    parse_ignored_apps(config, &ignored_apps_t);
  }
}

BOOL get_configured_monitor_workspace_num(Config *config, size_t monitor_num,
                                          int *workspace_num) {
  *workspace_num = NOT_FOUND;

  for (size_t i = 0; i < config->workspaces->size; i++) {
    if (config->workspaces->data[i]->bind_to_monitor == monitor_num) {
      *workspace_num = config->workspaces->data[i]->number;
      return TRUE;
    }
  }

  return FALSE;
}

BOOL get_configured_monitor_by_workspace_num(Config *config,
                                             size_t workspace_num,
                                             int *monitor_num) {
  *monitor_num = NOT_FOUND;

  for (size_t i = 0; i < config->workspaces->size; i++) {
    if (config->workspaces->data[i]->number == workspace_num &&
        config->workspaces->data[i]->bind_to_monitor != NOT_BOUND) {
      *monitor_num = config->workspaces->data[i]->bind_to_monitor;
      return TRUE;
    }
  }

  return FALSE;
}

BOOL get_configured__workspace_by_app_name(Config *config, char *app_name,
                                           int *workspace_num) {
  for (size_t i = 0; i < config->workspaces->size; i++) {
    for (size_t j = 0; j < config->workspaces->data[i]->bind_apps->size; j++) {
      if (strcmp(config->workspaces->data[i]->bind_apps->data[j], app_name) ==
          0) {
        *workspace_num = config->workspaces->data[i]->number;
        return TRUE;
      }
    }
  }

  return FALSE;
}

void parse_workspaces(Config *config, toml_datum_t *workspaces_t) {
  for (size_t i = 0; i < workspaces_t->u.arr.size; i++) {
    toml_datum_t workspace_t = workspaces_t->u.arr.elem[i];

    if (workspace_t.type != TOML_TABLE) {
      printf("'workspace[%zu]' element is not a table\n", i);
      continue;
    }

    toml_datum_t number_t = toml_get(workspace_t, "number");

    if (number_t.type != TOML_INT64) {
      printf("'workspace[%zu].names' element is not a number\n", i);
      continue;
    }

    WorkspaceConfig *workspace_config = malloc(sizeof(WorkspaceConfig));
    workspace_config->number = number_t.u.int64;
    workspace_config->bind_to_monitor = NOT_BOUND;
    workspace_config->persist = FALSE;
    workspace_config->bind_apps = malloc(sizeof(StrVector));
    INIT_VECTOR(workspace_config->bind_apps)

    toml_datum_t bind_to_monitor_t = toml_get(workspace_t, "bind_to_monitor");

    if (bind_to_monitor_t.type == TOML_INT64) {
      workspace_config->bind_to_monitor = bind_to_monitor_t.u.int64;
    }

    toml_datum_t persist_t = toml_get(workspace_t, "persist");

    if (persist_t.type == TOML_BOOLEAN &&
        workspace_config->bind_to_monitor != NOT_BOUND) {
      workspace_config->persist = persist_t.u.boolean;
    }

    toml_datum_t bind_apps_t = toml_get(workspace_t, "bind_apps");

    if (bind_apps_t.type == TOML_ARRAY) {
      for (size_t i = 0; i < bind_apps_t.u.arr.size; i++) {
        toml_datum_t elem = bind_apps_t.u.arr.elem[i];
        if (elem.type != TOML_STRING) {
          continue;
        }

        str_vec_add(workspace_config->bind_apps, elem.u.s);
      }
    }

    workspace_configs_vec_add(config->workspaces, workspace_config);
  }
}

void parse_ignored_apps(Config *config, toml_datum_t *ignored_apps_t) {
  for (size_t i = 0; i < ignored_apps_t->u.arr.size; i++) {
    toml_datum_t elem = ignored_apps_t->u.arr.elem[i];
    if (elem.type != TOML_STRING) {
      printf("'ingored_apps.names' element is not a string\n");
      continue;
    }

    str_vec_add(config->ignored_apps, elem.u.s);
  }
}