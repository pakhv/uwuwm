#include "structs.h"

void workspaces_vec_add(WorkspacesVector *arr, Workspace *el) {
  if (arr->capacity <= arr->size) {
    arr->capacity = 2 * (arr->size + 1);
    arr->data = realloc(arr->data, arr->capacity * sizeof(Workspace *));
  }

  arr->data[arr->size] = el;
  arr->size += 1;
}

void windows_vec_add(WindowsVector *arr, Window *el) {
  windows_vec_insert(arr, el, arr->size);
}

void windows_vec_insert(WindowsVector *arr, Window *el, size_t idx) {
  if (arr->capacity <= arr->size) {
    arr->capacity = 2 * (arr->size + 1);
    arr->data = realloc(arr->data, arr->capacity * sizeof(Window *));
  }

  for (size_t i = arr->size; i > idx; i--) {
    arr->data[i] = arr->data[i - 1];
  }

  arr->data[idx] = el;
  arr->size += 1;
}

void str_vec_add(StrVector *arr, const char *el) {
  if (arr->capacity <= arr->size) {
    arr->capacity = 2 * (arr->size + 1);
    arr->data = realloc(arr->data, arr->capacity * sizeof(char *));
  }

  char *new_el = malloc(MAX_EXE_NAME_LENGTH);
  strcpy(new_el, el);

  arr->data[arr->size] = new_el;
  arr->size += 1;
}

void monitors_vec_add(MonitorsVector *arr, HMONITOR el) {
  if (arr->capacity <= arr->size) {
    arr->capacity = 2 * (arr->size + 1);
    arr->data = realloc(arr->data, arr->capacity * sizeof(HMONITOR));
  }

  arr->data[arr->size] = el;
  arr->size += 1;
}

void workspace_configs_vec_add(WorkspaceConfigsVector *arr,
                               WorkspaceConfig *el) {
  if (arr->capacity <= arr->size) {
    arr->capacity = 2 * (arr->size + 1);
    arr->data = realloc(arr->data, arr->capacity * sizeof(WorkspaceConfig *));
  }

  arr->data[arr->size] = el;
  arr->size += 1;
}

void windows_vec_remove(WindowsVector *vec, size_t idx) {
  if (idx >= vec->size) {
    return;
  }

  for (size_t i = idx; i < vec->size - 1; i++) {
    vec->data[i] = vec->data[i + 1];
  }

  vec->size -= 1;
}

void cleanup(WmParams *wm_params) {
  WorkspacesVector *workspaces = wm_params->workspaces;
  WindowsVector *windows = NULL;

  for (size_t i = 0; i < workspaces->size; i++) {
    windows = workspaces->data[i]->windows;

    for (size_t j = 0; j < windows->size; j++) {
      if (windows->data[j] != NULL) {
        wm_params->taskbar->lpVtbl->AddTab(wm_params->taskbar,
                                           windows->data[j]->handle);

        free(windows->data[j]->process_name);
        free(windows->data[j]);
      }
    }

    free(windows);
    free(workspaces->data[i]);
  }

  free(workspaces->data);
  workspaces->size = 0;
  workspaces->capacity = 0;
  free(workspaces);

  cleanup_config(wm_params->config);
  wm_params->config = NULL;

  free(wm_params->monitors->data);
  wm_params->monitors->size = 0;
  wm_params->monitors->capacity = 0;
  free(wm_params->monitors);

  if (wm_params->taskbar != NULL) {
    wm_params->taskbar->lpVtbl->Release(wm_params->taskbar);
    wm_params->taskbar = NULL;
  }
}

void cleanup_window(Window *window) {
  free(window->process_name);
  window->handle = NULL;
  window->process_name = NULL;
  free(window);
}

void cleanup_config(Config *config) {
  WorkspaceConfigsVector *workspaces = config->workspaces;
  for (size_t i = 0; i < workspaces->size; i++) {
    for (size_t j = 0; j < workspaces->data[i]->bind_apps->size; j++) {
      free(workspaces->data[i]->bind_apps->data[j]);
    }

    free(workspaces->data[i]->bind_apps->data);
    workspaces->data[i]->bind_apps->size = 0;
    workspaces->data[i]->bind_apps->capacity = 0;
    free(workspaces->data[i]->bind_apps);

    workspaces->data[i]->bind_to_monitor = NOT_BOUND;
    workspaces->data[i]->number = 0;
    workspaces->data[i]->persist = FALSE;

    free(workspaces->data[i]);
  }

  free(workspaces->data);
  workspaces->capacity = 0;
  workspaces->size = 0;
  free(workspaces);

  StrVector *ignored_windows = config->ignored_apps;
  for (size_t i = 0; i < ignored_windows->size; i++) {
    free(ignored_windows->data[i]);
  }

  free(ignored_windows->data);
  ignored_windows->size = 0;
  ignored_windows->capacity = 0;
  free(ignored_windows);

  config->workspaces = NULL;
  config->ignored_apps = NULL;
  free(config);
}