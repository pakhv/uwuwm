#include "common.h"
#include "config.h"
#include <dwmapi.h>
#include <stdio.h>
#include <windows.h>

const char *ERROR_COULD_NOT_GET_MONITOR_INFO =
    "Failed to retrieve information about monitor %p\n";
const char *ERROR_COULD_NOT_POSITION_WINDOWS = "Failed to position windows\n";

BOOL CALLBACK enum_windows_proc(HWND h_wnd, LPARAM l_param);
BOOL CALLBACK enum_monitors_proc(HMONITOR h_monitor, HDC h_dev, LPRECT rect,
                                 LPARAM l_param);
BOOL init_com(WmParams *wm_params);

BOOL calculate_windows(WindowsVector *windows, LPRECT m_rect);
BOOL position_windows(HDWP hdwp, ITaskbarList *taskbar, WindowsVector *windows,
                      DWORD options);
BOOL is_window_manageable(HWND hwnd);
BOOL window_width_changed(HWND hwnd, RECT w_rect, WmParams *wm_params);
void move_window(HWND hwnd, RECT w_rect, WmParams *wm_params);

void check_all_windows_user_sized(Workspace *active_workspace, HWND hwnd);
BOOL map_to_window_coords(HWND hwnd, LPRECT t_rect);
size_t get_window_auto_width(WindowsVector *windows, LPRECT m_rect);
void rearrange_windows(WindowsVector *windows, int w_idx, int s_idx);
void restore_active_tracking(WmParams *wm_params);
BOOL is_window_ignored(StrVector *ignored_windows, char *p_name);

BOOL get_window_idx(Workspace *workspace, HWND hwnd, size_t *idx);
BOOL get_window(Workspace *workspace, HWND hwnd, Window **window);
Workspace *get_workspace(WmParams *wm_params, size_t num);
BOOL active_window_belongs_to_active_workspace(WmParams *wm_params, HWND *hwnd);
void highlight_window(HWND hwnd, BOOL is_active);
void find_next_visible_window(WindowsVector *windows, size_t start_idx,
                              BOOL forward_search, size_t *idx);

void select_existing_workspace(Workspace *workspace, WmParams *wm_params,
                               HMONITOR hmonitor);
void set_cursor_on_monitor(HMONITOR hmonitor);

void set_prev_next_workspace_visibility(Workspace *prev_workspace,
                                        Workspace *next_workspace);
BOOL move_to_next_workspace(WmParams *wm_params, Workspace *active_workspace,
                            BOOL forward_search, Workspace **next_workspace);
BOOL window_moved_to_diff_monitor(WmParams *wm_params, HWND hwnd, RECT w_rect);
void create_workspaces(WmParams *wm_params);
int compare_monitors(const void *a, const void *b);
int compare_workspaces(const void *a, const void *b);
void load_wm_config(WmParams *wm_params);
size_t get_next_min_workspace_num(WmParams *wm_params, size_t monitor_num);
void set_workspace_visbility_on_monitor(WmParams *wm_params,
                                        size_t workspace_num,
                                        HMONITOR hmonitor);
HMONITOR get_monitor_by_workspace_num(WmParams *wm_params,
                                      size_t workspace_num);

BOOL init(WmParams *wm_params, BOOL reload) {
  if (!reload) {
    wm_params->config = NULL;
  }
  load_wm_config(wm_params);

  wm_params->monitors = malloc(sizeof(MonitorsVector));
  INIT_VECTOR(wm_params->monitors)

  wm_params->workspaces = malloc(sizeof(WorkspacesVector));
  INIT_VECTOR(wm_params->workspaces)

  if (!init_com(wm_params)) {
    printf("COM initialization failed\n");
    return FALSE;
  }

  EnumDisplayMonitors(NULL, NULL, enum_monitors_proc, (LPARAM)wm_params);
  if (wm_params->monitors->size == 0) {
    printf("No monitors found. Exiting...\n");
    return FALSE;
  }
  create_workspaces(wm_params);

  EnumWindows(enum_windows_proc, (LPARAM)wm_params);

  if (!reload) {
    // set_active_tracking(wm_params);
  }

  return TRUE;
}

void load_wm_config(WmParams *wm_params) {
  wm_params->config = malloc(sizeof(Config));
  wm_params->config->ignored_apps = NULL;
  wm_params->config->workspaces = NULL;

  load_config(wm_params->config);
}

void create_workspaces(WmParams *wm_params) {
  qsort(wm_params->monitors->data, wm_params->monitors->size, sizeof(HMONITOR),
        compare_monitors);

  for (size_t i = 0; i < wm_params->monitors->size; i++) {
    int workspace_num = NOT_FOUND;
    if (!get_configured_monitor_workspace_num(wm_params->config, i,
                                              &workspace_num)) {
      workspace_num = get_next_min_workspace_num(wm_params, i);
    }

    Workspace *workspace = get_or_create_workspace(
        wm_params, workspace_num, wm_params->monitors->data[i]);
    workspace->visible = TRUE;
  }

  wm_params->active_workspace = wm_params->workspaces->data[0]->num;
}

BOOL CALLBACK enum_windows_proc(HWND hwnd, LPARAM l_param) {
  WmParams *wm_params = (WmParams *)l_param;

  Workspace *active_workspace = get_active_workspace(wm_params);
  if (active_workspace == NULL) {
    printf("Couldn't find active workspace\n");
    return FALSE;
  }

  add_window(wm_params, hwnd);

  return TRUE;
}

BOOL CALLBACK enum_monitors_proc(HMONITOR hmonitor, HDC h_dev, LPRECT rect,
                                 LPARAM l_param) {
  MONITORINFO m_info;
  m_info.cbSize = sizeof(MONITORINFO);

  if (GetMonitorInfo(hmonitor, &m_info)) {
    printf("Monitor (%p): %d %d %d %d\n", hmonitor, m_info.rcWork.left,
           m_info.rcWork.right, m_info.rcWork.top, m_info.rcWork.bottom);
  }

  WmParams *wm_params = (WmParams *)l_param;
  monitors_vec_add(wm_params->monitors, hmonitor);

  return TRUE;
}

BOOL init_com(WmParams *wm_params) {
  HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
  if (FAILED(hr)) {
    return FALSE;
  }

  ITaskbarList *taskbar = NULL;
  hr = CoCreateInstance(&CLSID_TaskbarList, NULL, CLSCTX_INPROC_SERVER,
                        &IID_ITaskbarList, (void **)&taskbar);

  if (SUCCEEDED(hr)) {
    taskbar->lpVtbl->HrInit(taskbar);
    wm_params->taskbar = taskbar;

    return TRUE;
  }

  CoUninitialize();

  return FALSE;
}

void calculate_and_position_visible_workspaces(WmParams *wm_params) {
  for (size_t i = 0; i < wm_params->workspaces->size; i++) {
    if (wm_params->workspaces->data[i]->visible) {
      calculate_workspace_windows(wm_params->workspaces->data[i]);
    }
  }

  position_workspaces_windows(wm_params, 0);
}

void calculate_windows_init(WmParams *params) {
  for (size_t i = 0; i < params->workspaces->size; i++) {
    Workspace *workspace = params->workspaces->data[i];

    calculate_workspace_windows(workspace);
  }
}

void calculate_workspace_windows(Workspace *workspace) {
  WindowsVector *v_windows = malloc(sizeof(WindowsVector));
  INIT_VECTOR(v_windows)

  MONITORINFO m_info;
  m_info.cbSize = sizeof(MONITORINFO);

  if (!GetMonitorInfo(workspace->monitor, &m_info)) {
    printf(ERROR_COULD_NOT_GET_MONITOR_INFO, workspace->monitor);
    goto Cleanup;
  }

  for (size_t i = 0; i < workspace->windows->size; i++) {
    Window *window = workspace->windows->data[i];

    if (window->events_paused) {
      continue;
    }

    window->minimized = IsIconic(window->handle);

    if (!window->minimized) {
      windows_vec_add(v_windows, window);
    }
  }

  calculate_windows(v_windows, &m_info.rcWork);

Cleanup:
  free(v_windows);
}

BOOL calculate_windows(WindowsVector *windows, LPRECT m_rect) {
  if (windows->size == 0) {
    return TRUE;
  }

  size_t w_width = get_window_auto_width(windows, m_rect);
  size_t l_shift = m_rect->left;

  for (size_t i = 0; i < windows->size; i++) {
    size_t width =
        windows->data[i]->user_sized
            ? windows->data[i]->w_rect.right - windows->data[i]->w_rect.left
            : w_width;

    RECT position = {.left = l_shift,
                     .right = l_shift + width,
                     .top = m_rect->top,
                     .bottom = m_rect->bottom};

    windows->data[i]->w_rect = position;
    l_shift += width;
  }

  return TRUE;
}

void position_workspaces_windows(WmParams *wm_params, DWORD options) {
  options = options & ~WP_VISIBLE;
  size_t w_num = get_windows_number(wm_params);

  HDWP hdwp = BeginDeferWindowPos(w_num);
  if (hdwp == NULL) {
    printf(ERROR_COULD_NOT_POSITION_WINDOWS);
    return;
  }

  for (size_t i = 0; i < wm_params->workspaces->size; i++) {
    Workspace *workspace = wm_params->workspaces->data[i];

    if (workspace->visible) {
      if (!position_windows(hdwp, wm_params->taskbar, workspace->windows,
                            options | WP_VISIBLE)) {
        return;
      }

      continue;
    }

    if (!position_windows(hdwp, wm_params->taskbar, workspace->windows,
                          options)) {
      return;
    }
  }

  if (!EndDeferWindowPos(hdwp)) {
    printf(ERROR_COULD_NOT_POSITION_WINDOWS);
  }

  log_state(wm_params);
}

BOOL position_windows(HDWP hdwp, ITaskbarList *taskbar, WindowsVector *windows,
                      DWORD options) {
  if (windows->size == 0) {
    return TRUE;
  }

  BOOL visible = options & WP_VISIBLE;
  BOOL shutdown = options & WP_SHUTDOWN;

  HWND f_hwnd = GetForegroundWindow();

  for (size_t i = 0; i < windows->size; i++) {
    if (windows->data[i]->minimized) {
      continue;
    }

    Window *window = windows->data[i];
    RECT w_rect = window->w_rect;

    highlight_window(window->handle, !shutdown && window->handle == f_hwnd);

    if (!map_to_window_coords(window->handle, &w_rect)) {
      printf("Failed to get window gaps %s\n", windows->data[i]->process_name);
      continue;
    }

    if (!visible && !shutdown) {
      size_t w_width = w_rect.right - w_rect.left;
      w_rect.left = HIDDEN_WINDOW_X;
      w_rect.right = HIDDEN_WINDOW_X + w_width;
    }

    HDWP def_hdpw =
        DeferWindowPos(hdwp, window->handle, NULL, w_rect.left, w_rect.top,
                       w_rect.right - w_rect.left, w_rect.bottom - w_rect.top,
                       SWP_NOZORDER | SWP_NOACTIVATE);

    if (def_hdpw == NULL) {
      print_last_error();
      return FALSE;
    }

    if (visible) {
      taskbar->lpVtbl->AddTab(taskbar, window->handle);
    } else {
      taskbar->lpVtbl->DeleteTab(taskbar, window->handle);
    }
  }

  return TRUE;
}

void move_active_window_to_workspace(WmParams *wm_params, size_t num) {
  HWND hwnd = NULL;
  if (!active_window_belongs_to_active_workspace(wm_params, &hwnd)) {
    return;
  }

  Workspace *active_workspace = get_active_workspace(wm_params);
  HMONITOR monitor = get_monitor_by_workspace_num(wm_params, num);

  Workspace *new_window_workspace =
      get_or_create_workspace(wm_params, num, monitor);
  set_workspace_visbility_on_monitor(wm_params, num, monitor);

  if (new_window_workspace->num == wm_params->active_workspace) {
    return;
  }

  Window *window_to_move = NULL;
  remove_window(hwnd, wm_params->workspaces, &window_to_move);
  windows_vec_add(new_window_workspace->windows, window_to_move);

  set_prev_next_workspace_visibility(active_workspace, new_window_workspace);

  wm_params->active_workspace = num;

  calculate_and_position_visible_workspaces(wm_params);
}

void close_window(WmParams *wm_params) {
  HWND hwnd = NULL;
  if (!active_window_belongs_to_active_workspace(wm_params, &hwnd)) {
    return;
  }

  PostMessage(hwnd, WM_CLOSE, 0, 0);
}

void toggle_wm_pause(WmParams *wm_params) {
  wm_params->pause_wm = !wm_params->pause_wm;

  if (!wm_params->pause_wm) {
    Workspace *active_workspace = get_active_workspace(wm_params);
    calculate_workspace_windows(active_workspace);
  }

  position_workspaces_windows(wm_params,
                              wm_params->pause_wm ? WM_SHOWWINDOW : 0);
}

void toggle_window_pause(WmParams *wm_params) {
  HWND hwnd = NULL;
  if (!active_window_belongs_to_active_workspace(wm_params, &hwnd)) {
    return;
  }

  Workspace *active_workspace = get_active_workspace(wm_params);

  Window *window;
  if (!get_window(active_workspace, hwnd, &window)) {
    return;
  }

  window->events_paused = !window->events_paused;

  calculate_and_position_visible_workspaces(wm_params);
}

void minimize_restore(WmParams *wm_params) {
  HWND hwnd = NULL;
  if (!active_window_belongs_to_active_workspace(wm_params, &hwnd)) {
    return;
  }

  Workspace *active_workspace = get_active_workspace(wm_params);

  Window *window;
  if (!get_window(active_workspace, hwnd, &window)) {
    return;
  }

  int command = window->minimized ? SW_RESTORE : SW_MINIMIZE;
  ShowWindow(hwnd, command);

  calculate_and_position_visible_workspaces(wm_params);

  focus_window_if_none_focused(wm_params, hwnd);
}

void swap_windows(WmParams *wm_params, DWORD direction) {
  if (direction != MOD_ALT_SHIFT_LEFT && direction != MOD_ALT_SHIFT_RIGHT) {
    return;
  }

  HWND hwnd = NULL;
  if (!active_window_belongs_to_active_workspace(wm_params, &hwnd)) {
    return;
  }

  Workspace *active_workspace = get_active_workspace(wm_params);

  size_t idx;
  if (!get_window_idx(active_workspace, hwnd, &idx)) {
    return;
  }

  size_t target_idx;
  find_next_visible_window(active_workspace->windows, idx,
                           direction == MOD_ALT_SHIFT_RIGHT, &target_idx);

  if (target_idx == idx) {
    Workspace *next_workspace = NULL;
    if (move_to_next_workspace(wm_params, active_workspace,
                               direction == MOD_ALT_SHIFT_RIGHT,
                               &next_workspace)) {
      Window *window_to_move = NULL;
      remove_window(hwnd, wm_params->workspaces, &window_to_move);
      windows_vec_insert(
          next_workspace->windows, window_to_move,
          direction == MOD_ALT_SHIFT_RIGHT ? 0 : next_workspace->windows->size);
      set_prev_next_workspace_visibility(active_workspace, next_workspace);
      wm_params->active_workspace = next_workspace->num;

      calculate_and_position_visible_workspaces(wm_params);
    }

    return;
  }

  Window *tmp_window = active_workspace->windows->data[idx];
  active_workspace->windows->data[idx] =
      active_workspace->windows->data[target_idx];
  active_workspace->windows->data[target_idx] = tmp_window;

  calculate_and_position_visible_workspaces(wm_params);
}

void move_focus(WmParams *wm_params, DWORD direction) {
  if (direction != MOD_ALT_LEFT && direction != MOD_ALT_RIGHT) {
    return;
  }

  Workspace *active_workspace = get_active_workspace(wm_params);

  HWND hwnd = NULL;
  if (!active_window_belongs_to_active_workspace(wm_params, &hwnd)) {
    if (active_workspace->windows->size > 0) {
      SetForegroundWindow(active_workspace->windows->data[0]->handle);
    }

    return;
  }

  size_t idx;
  if (!get_window_idx(active_workspace, hwnd, &idx)) {
    return;
  }

  size_t target_idx;
  find_next_visible_window(active_workspace->windows, idx,
                           direction == MOD_ALT_RIGHT, &target_idx);

  if (target_idx == idx) {
    Workspace *next_workspace = NULL;
    if (move_to_next_workspace(wm_params, active_workspace,
                               direction == MOD_ALT_RIGHT, &next_workspace)) {
      if (next_workspace->windows->size == 0) {
        return;
      }

      size_t new_start_idx =
          direction == MOD_ALT_RIGHT ? 0 : next_workspace->windows->size - 1;
      size_t new_idx = new_start_idx;
      find_next_visible_window(next_workspace->windows, new_start_idx,
                               direction == MOD_ALT_RIGHT, &new_idx);
      SetForegroundWindow(next_workspace->windows->data[new_idx]->handle);
    }

    return;
  }

  SetForegroundWindow(active_workspace->windows->data[target_idx]->handle);
}

void highlight_window(HWND hwnd, BOOL is_active) {
  COLORREF color = is_active ? WINDOW_HIGHLIGHT_ON : WINDOW_HIGHLIGHT_OFF;
  HRESULT hr =
      DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR, &color, sizeof(color));

  if (FAILED(hr)) {
    printf("Failed to highlight active workspace windows\n");
  }
}

void restore_windows(WmParams *wm_params) {
  position_workspaces_windows(wm_params, WP_SHUTDOWN);
  // restore_active_tracking(wm_params);
}

BOOL map_to_window_coords(HWND hwnd, LPRECT t_rect) {
  RECT real_w_rect = {0};
  if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS,
                                   &real_w_rect, sizeof(RECT)))) {
    return FALSE;
  }

  RECT w_rect = {0};
  if (!GetWindowRect(hwnd, &w_rect)) {
    return FALSE;
  }

  int l_gap = real_w_rect.left - w_rect.left;
  int r_gap = w_rect.right - real_w_rect.right;
  int t_gap = real_w_rect.top - w_rect.top;
  int b_gap = w_rect.bottom - real_w_rect.bottom;

  t_rect->left -= l_gap;
  t_rect->right += r_gap;
  t_rect->top -= t_gap;
  t_rect->bottom += b_gap;

  return TRUE;
}

void extract_exe_name(char *path, DWORD p_l, char *name) {
  size_t last_slash = -1;

  for (size_t i = 0; i < p_l; i++) {
    if (path[i] == '\\') {
      last_slash = i;
    }
  }

  size_t name_l = p_l - 1 - last_slash;

  for (size_t i = 0; i < name_l; i++) {
    name[i] = path[last_slash + 1 + i];
  }

  name[name_l] = '\0';
}

void get_process_name_by_window(HWND hwnd, char *p_name) {
  DWORD p_id = 0;
  if (!GetWindowThreadProcessId(hwnd, &p_id)) {
    return;
  }

  HANDLE h_p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p_id);
  char p_full_path[MAX_EXE_PATH_LENGTH];
  DWORD p_path_l = MAX_EXE_PATH_LENGTH;

  if (!QueryFullProcessImageNameA(h_p, 0, p_full_path, &p_path_l)) {
    return;
  }

  CloseHandle(h_p);

  extract_exe_name(p_full_path, p_path_l, p_name);
}

size_t get_windows_number(WmParams *wm_params) {
  size_t w_num = 0;
  for (size_t i = 0; i < wm_params->workspaces->size; i++) {
    w_num += wm_params->workspaces->data[i]->windows->size;
  }

  return w_num;
}

Workspace *get_active_workspace(WmParams *wm_params) {
  for (size_t i = 0; i < wm_params->workspaces->size; i++) {
    if (wm_params->workspaces->data[i]->num == wm_params->active_workspace) {
      return wm_params->workspaces->data[i];
    }
  }

  return NULL;
}

Workspace *select_workspace(WmParams *wm_params, size_t num) {
  Workspace *active_workspace = get_active_workspace(wm_params);

  if (num == wm_params->active_workspace) {
    return active_workspace;
  }

  HMONITOR original_monitor = active_workspace->monitor;
  HMONITOR monitor = get_monitor_by_workspace_num(wm_params, num);

  Workspace *workspace = get_or_create_workspace(wm_params, num, monitor);
  set_workspace_visbility_on_monitor(wm_params, num, monitor);

  set_prev_next_workspace_visibility(active_workspace, workspace);

  wm_params->active_workspace = num;
  calculate_and_position_visible_workspaces(wm_params);

  if (workspace->monitor != original_monitor) {
    set_cursor_on_monitor(workspace->monitor);
  }

  return workspace;
}

Workspace *get_or_create_workspace(WmParams *wm_params, size_t num,
                                   HMONITOR hmonitor) {
  Workspace *workspace = get_workspace(wm_params, num);
  if (workspace != NULL) {
    if (workspace->windows->size == 0) {
      select_existing_workspace(workspace, wm_params, hmonitor);
    }

    return workspace;
  }

  Workspace *new_workspace = malloc(sizeof(Workspace));
  workspaces_vec_add(wm_params->workspaces, new_workspace);

  new_workspace->num = num;
  new_workspace->visible = FALSE;
  new_workspace->monitor = hmonitor;
  new_workspace->windows = malloc(sizeof(WindowsVector));
  INIT_VECTOR(new_workspace->windows);

  qsort(wm_params->workspaces->data, wm_params->workspaces->size,
        sizeof(Workspace *), compare_workspaces);

  return new_workspace;
}

void select_existing_workspace(Workspace *workspace, WmParams *wm_params,
                               HMONITOR hmonitor) {
  int monitor_num = NOT_FOUND;

  if (get_configured_monitor_by_workspace_num(wm_params->config, workspace->num,
                                              &monitor_num) &&
      monitor_num < wm_params->monitors->size) {
    // no need to change workspace monitor since it's been bound in a user
    // config
    return;
  }

  // selected workspace belongs the same monitor as prev workspace
  if (workspace->monitor == hmonitor) {
    return;
  }

  for (size_t i = 0; i < wm_params->workspaces->size; i++) {
    if (wm_params->workspaces->data[i] == workspace) {
      continue;
    }

    // there is a workspace that belongs to the monitor
    if (wm_params->workspaces->data[i]->monitor == workspace->monitor) {
      workspace->monitor = hmonitor;
    }
  }
}

void set_cursor_on_monitor(HMONITOR hmonitor) {
  MONITORINFO m_info;
  m_info.cbSize = sizeof(MONITORINFO);

  if (!GetMonitorInfo(hmonitor, &m_info)) {
    printf(ERROR_COULD_NOT_GET_MONITOR_INFO, hmonitor);
  }

  int x_pos =
      m_info.rcWork.left + (m_info.rcWork.right - m_info.rcWork.left) / 2;
  int y_pos =
      m_info.rcWork.bottom + (m_info.rcWork.top - m_info.rcWork.bottom) / 2;
  printf("Cursor position (%d, %d)", x_pos, y_pos);

  if (!SetCursorPos(x_pos, y_pos)) {
    print_last_error();
  }
}

BOOL is_window_manageable(HWND hwnd) {
  if (!IsWindow(hwnd)) {
    return FALSE;
  }

  if (!IsWindowVisible(hwnd)) {
    return FALSE;
  }

  LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
  LONG_PTR exStyle = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
  if (exStyle & WS_EX_TOOLWINDOW || exStyle & WS_SYSMENU == 0 ||
      exStyle & WS_EX_APPWINDOW == 0 || !(style & WS_CAPTION)) {
    return FALSE;
  }

  int cloaked = 0;
  HRESULT hr =
      DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
  if (SUCCEEDED(hr) && cloaked != 0) {
    return FALSE;
  }

  return TRUE;
}

BOOL add_window(WmParams *wm_params, HWND hwnd) {
  if (!is_window_manageable(hwnd)) {
    return FALSE;
  }

  Window *window = malloc(sizeof(Window));

  window->process_name = malloc(sizeof(char) * MAX_EXE_NAME_LENGTH);
  get_process_name_by_window(hwnd, window->process_name);

  if (is_window_ignored(wm_params->config->ignored_apps,
                        window->process_name)) {
    free(window->process_name);
    free(window);
    return TRUE;
  }

  window->handle = hwnd;
  window->user_sized = FALSE;
  window->minimized = FALSE;
  window->events_paused = FALSE;

  WindowsVector *windows = NULL;

  int workspace_num = NOT_FOUND;
  if (get_configured__workspace_by_app_name(
          wm_params->config, window->process_name, &workspace_num)) {
    HMONITOR monitor = get_monitor_by_workspace_num(wm_params, workspace_num);
    Workspace *workspace =
        get_or_create_workspace(wm_params, workspace_num, monitor);
    windows = workspace->windows;
  } else {
    Workspace *active_workspace = get_active_workspace(wm_params);
    windows = active_workspace->windows;
  }

  windows_vec_add(windows, window);

  if (IsZoomed(window->handle)) {
    ShowWindow(window->handle, SW_RESTORE);
  }

  printf("Added window with process name \"%s\"\n", window->process_name);

  return TRUE;
}

BOOL remove_window(HWND hwnd, WorkspacesVector *workspaces,
                   Window **removed_window) {
  for (size_t i = 0; i < workspaces->size; i++) {
    WindowsVector *windows = workspaces->data[i]->windows;

    for (size_t j = 0; j < windows->size; j++) {
      if (windows->data[j]->handle == hwnd) {
        printf("Removing window \"%s\" from namespace %zu\n",
               windows->data[j]->process_name, workspaces->data[i]->num);

        *removed_window = windows->data[j];
        windows_vec_remove(windows, j);

        return TRUE;
      }
    }
  }

  return FALSE;
}

BOOL remove_window_with_cleanup(HWND hwnd, WorkspacesVector *workspaces) {
  Window *window_to_remove = NULL;
  if (remove_window(hwnd, workspaces, &window_to_remove)) {
    cleanup_window(window_to_remove);

    return TRUE;
  }

  return FALSE;
}

void set_active_workspace(HWND hwnd, WmParams *wm_params) {
  for (size_t i = 0; i < wm_params->workspaces->size; i++) {
    for (size_t j = 0; j < wm_params->workspaces->data[i]->windows->size; j++) {
      if (wm_params->workspaces->data[i]->windows->data[j]->handle != hwnd) {
        continue;
      }

      if (wm_params->workspaces->data[i]->num != wm_params->active_workspace) {
        select_workspace(wm_params, wm_params->workspaces->data[i]->num);
      }

      return;
    }
  }
}

void set_active_tracking(WmParams *wm_params) {
  if (!SystemParametersInfo(SPI_GETACTIVEWINDOWTRACKING, 0,
                            (void *)&wm_params->active_tracking, 0)) {
    print_last_error();
    return;
  }

  if (!SystemParametersInfo(SPI_SETACTIVEWINDOWTRACKING, 0, (void *)FALSE,
                            SPIF_UPDATEINIFILE | SPIF_SENDCHANGE)) {
    print_last_error();
    return;
  }

  if (!SystemParametersInfo(SPI_GETACTIVEWNDTRKZORDER, 0,
                            (void *)&wm_params->active_zorder, 0)) {
    print_last_error();
    return;
  }

  if (!SystemParametersInfo(SPI_SETACTIVEWNDTRKZORDER, 0, (void *)FALSE,
                            SPIF_UPDATEINIFILE | SPIF_SENDCHANGE)) {
    print_last_error();
    return;
  }
}

void restore_active_tracking(WmParams *wm_params) {
  if (!SystemParametersInfo(SPI_SETACTIVEWINDOWTRACKING, 0,
                            (void *)(UINT_PTR)wm_params->active_tracking,
                            SPIF_UPDATEINIFILE | SPIF_SENDCHANGE)) {
    print_last_error();
    return;
  }

  if (!SystemParametersInfo(SPI_SETACTIVEWNDTRKZORDER, 0,
                            (void *)(UINT_PTR)wm_params->active_zorder,
                            SPIF_UPDATEINIFILE | SPIF_SENDCHANGE)) {
    print_last_error();
    return;
  }
}

void log_state(WmParams *wm_params) {
  printf("\n-------\n");
  printf("Active workspace: %zu\n\n", wm_params->active_workspace);

  for (size_t i = 0; i < wm_params->workspaces->size; i++) {
    Workspace *workspace = wm_params->workspaces->data[i];

    printf("Workspace %zu (Monitor: %p):\n", workspace->num,
           workspace->monitor);
    for (size_t j = 0; j < workspace->windows->size; j++) {
      if (workspace->windows->data[j] == NULL) {
        continue;
      }

      Window *window = workspace->windows->data[j];
      printf("  %s: position (l = %d t = %d r = %d b = %d); hwnd (%p); "
             "Minimized: %d; Events Paused: %d; User Sized: %d\n",
             window->process_name, window->w_rect.left, window->w_rect.top,
             window->w_rect.right, window->w_rect.bottom, window->handle,
             window->minimized, window->events_paused, window->user_sized);
    }
  }

  printf("\n-------\n");
}

BOOL is_window_tracked(HWND hwnd, WmParams *wm_params) {
  for (size_t i = 0; i < wm_params->workspaces->size; i++) {
    Workspace *workspace = wm_params->workspaces->data[i];

    for (size_t j = 0; j < workspace->windows->size; j++) {
      if (workspace->windows->data[j]->handle == hwnd) {
        return TRUE;
      }
    }
  }

  return FALSE;
}

BOOL window_width_changed(HWND hwnd, RECT w_rect, WmParams *wm_params) {
  Workspace *active_workspace = get_active_workspace(wm_params);

  Window *window = NULL;
  if (!get_window(active_workspace, hwnd, &window)) {
    printf("Window width is not changed. Couldn't find the window (%p)\n",
           hwnd);
    return FALSE;
  }

  BOOL same_width = (window->w_rect.right - window->w_rect.left) ==
                    (w_rect.right - w_rect.left);

  if (!same_width) {
    window->user_sized = TRUE;
    window->w_rect = w_rect;

    check_all_windows_user_sized(active_workspace, hwnd);
  }

  return !same_width;
}

void move_window(HWND hwnd, RECT w_rect, WmParams *wm_params) {
  Workspace *active_workspace = get_active_workspace(wm_params);

  size_t w_idx;
  if (!get_window_idx(active_workspace, hwnd, &w_idx)) {
    printf("Couldn't find a window to move\n");
    return;
  }

  if (window_moved_to_diff_monitor(wm_params, hwnd, w_rect)) {
    active_workspace = get_active_workspace(wm_params);
  }

  int s_idx = -1;
  for (size_t i = 0; i < active_workspace->windows->size; i++) {
    if (i == w_idx) {
      continue;
    }

    Window *cur_window = active_workspace->windows->data[i];

    size_t mid_point = (cur_window->w_rect.right + cur_window->w_rect.left) / 2;
    BOOL swap = i < w_idx ? mid_point >= w_rect.left
                          : cur_window->w_rect.left <= w_rect.left;
    if (swap) {
      s_idx = i;

      if (s_idx < w_idx) {
        break;
      }
    }
  }

  if (s_idx < 0) {
    return;
  }

  rearrange_windows(active_workspace->windows, w_idx, s_idx);
}

void window_moved_or_resized(HWND hwnd, WmParams *wm_params) {
  RECT w_rect = {0};
  if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &w_rect,
                                   sizeof(RECT)))) {
    return;
  }

  if (!window_width_changed(hwnd, w_rect, wm_params)) {
    move_window(hwnd, w_rect, wm_params);
  }
}

size_t get_window_auto_width(WindowsVector *windows, LPRECT m_rect) {
  size_t m_width = m_rect->right - m_rect->left;
  size_t user_sized_count = 0;
  size_t reserved_width = 0;

  WindowsVector *user_sized_windows = malloc(sizeof(WindowsVector));
  INIT_VECTOR(user_sized_windows);

  for (size_t i = 0; i < windows->size; i++) {
    if (windows->data[i]->user_sized) {
      user_sized_count++;
      reserved_width +=
          windows->data[i]->w_rect.right - windows->data[i]->w_rect.left;
      windows_vec_add(user_sized_windows, windows->data[i]);
    }
  }

  if (reserved_width > m_width || windows->size == user_sized_count) {
    for (size_t i = 0; i < user_sized_windows->size; i++) {
      user_sized_windows->data[i]->user_sized = FALSE;
    }
    reserved_width = 0;
    user_sized_count = 0;
  }

  free(user_sized_windows);

  return (m_width - reserved_width) / (windows->size - user_sized_count);
}

void check_all_windows_user_sized(Workspace *active_workspace, HWND hwnd) {
  size_t user_sized_count = 0;

  for (size_t j = 0; j < active_workspace->windows->size; j++) {
    if (active_workspace->windows->data[j]->user_sized) {
      user_sized_count++;
    }
  }

  if (active_workspace->windows->size == user_sized_count) {
    for (size_t j = 0; j < active_workspace->windows->size; j++) {
      if (active_workspace->windows->data[j]->handle != hwnd) {
        active_workspace->windows->data[j]->user_sized = FALSE;
      }
    }
  }
}

void rearrange_windows(WindowsVector *windows, int w_idx, int s_idx) {
  Window *window = windows->data[w_idx];

  if ((w_idx - s_idx) > 0) {
    for (size_t i = w_idx; i > s_idx; i--) {
      windows->data[i] = windows->data[i - 1];
    }
  } else {
    for (size_t i = w_idx; i < s_idx; i++) {
      windows->data[i] = windows->data[i + 1];
    }
  }

  windows->data[s_idx] = window;
}

BOOL skip_window(WmParams *wm_params, HWND hwnd) {
  char p_name[MAX_EXE_NAME_LENGTH];
  get_process_name_by_window(hwnd, p_name);

  if (is_window_ignored(wm_params->config->ignored_apps, p_name)) {
    return TRUE;
  }

  for (size_t i = 0; i < wm_params->workspaces->size; i++) {
    size_t idx;
    if (get_window_idx(wm_params->workspaces->data[i], hwnd, &idx)) {
      return wm_params->workspaces->data[i]->windows->data[idx]->events_paused;
    }
  }

  return FALSE;
}

void save_window_position(HWND hwnd, WmParams *wm_params) {
  Workspace *active_workspace = get_active_workspace(wm_params);

  size_t idx;
  if (get_window_idx(active_workspace, hwnd, &idx)) {
    GetWindowRect(hwnd, &active_workspace->windows->data[idx]->w_rect);
  }
}

BOOL is_window_ignored(StrVector *ignored_windows, char *p_name) {
  for (size_t i = 0; i < ignored_windows->size; i++) {
    if (strcmp(ignored_windows->data[i], p_name) == 0) {
      return TRUE;
    }
  }

  return FALSE;
}

BOOL get_window_idx(Workspace *workspace, HWND hwnd, size_t *idx) {
  for (size_t i = 0; i < workspace->windows->size; i++) {
    if (workspace->windows->data[i]->handle == hwnd) {
      *idx = i;
      return TRUE;
    }
  }

  return FALSE;
}

BOOL get_window(Workspace *workspace, HWND hwnd, Window **window) {
  size_t idx = 0;
  if (!get_window_idx(workspace, hwnd, &idx)) {
    return FALSE;
  }

  *window = workspace->windows->data[idx];
  return TRUE;
}

Workspace *get_workspace(WmParams *wm_params, size_t num) {
  for (size_t i = 0; i < wm_params->workspaces->size; i++) {
    if (wm_params->workspaces->data[i]->num == num) {
      return wm_params->workspaces->data[i];
    }
  }

  return NULL;
}

BOOL active_window_belongs_to_active_workspace(WmParams *wm_params,
                                               HWND *hwnd) {
  *hwnd = GetForegroundWindow();
  if (hwnd == NULL) {
    printf("No active windows at the moment\n");
    return FALSE;
  }

  Workspace *active_workspace = get_active_workspace(wm_params);

  size_t idx;
  if (!get_window_idx(active_workspace, *hwnd, &idx)) {
    printf("Active window doesn't belong to the active "
           "workspace (%p)\n",
           *hwnd);
    return FALSE;
  }

  return TRUE;
}

void find_next_visible_window(WindowsVector *windows, size_t start_idx,
                              BOOL forward_search, size_t *idx) {
  *idx = start_idx;
  if (forward_search && start_idx >= windows->size - 1 ||
      !forward_search && start_idx == 0) {
    return;
  }

  if (forward_search) {
    for (size_t i = start_idx + 1; i < windows->size; i++) {
      if (!windows->data[i]->minimized && !windows->data[i]->events_paused) {
        *idx = i;
        return;
      }
    }

    return;
  }

  for (int i = start_idx - 1; i >= 0; i--) {
    if (!windows->data[i]->minimized && !windows->data[i]->events_paused) {
      *idx = i;
      return;
    }
  }
}

void focus_window_if_none_focused(WmParams *wm_params, HWND last_focused_hwnd) {
  Workspace *active_workspace = get_active_workspace(wm_params);

  if (active_workspace->windows->size == 0) {
    return;
  }

  for (size_t i = 0; i < active_workspace->windows->size; i++) {
    if (!active_workspace->windows->data[i]->minimized ||
        !active_workspace->windows->data[i]->events_paused) {
      return;
    }
  }

  size_t next_window_idx;
  if (!get_window_idx(active_workspace, last_focused_hwnd, &next_window_idx)) {
    next_window_idx = 0;
  } else {
    next_window_idx = next_window_idx + 1 >= active_workspace->windows->size
                          ? 0
                          : next_window_idx + 1;
  }

  SetForegroundWindow(active_workspace->windows->data[next_window_idx]->handle);
}

void set_prev_next_workspace_visibility(Workspace *prev_workspace,
                                        Workspace *next_workspace) {
  next_workspace->visible = TRUE;

  if (prev_workspace->monitor == next_workspace->monitor) {
    prev_workspace->visible = FALSE;
  }
}

BOOL move_to_next_workspace(WmParams *wm_params, Workspace *active_workspace,
                            BOOL forward_search, Workspace **next_workspace) {
  MONITORINFO am_info, m_info;
  am_info.cbSize = sizeof(MONITORINFO);
  m_info.cbSize = sizeof(MONITORINFO);

  if (!GetMonitorInfo(active_workspace->monitor, &am_info)) {
    printf(ERROR_COULD_NOT_GET_MONITOR_INFO, active_workspace->monitor);
  }

  int d_coord = 0;

  for (size_t i = 0; i < wm_params->workspaces->size; i++) {
    if (wm_params->workspaces->data[i] == active_workspace ||
        !wm_params->workspaces->data[i]->visible) {
      continue;
    }

    Workspace *cur_workspace = wm_params->workspaces->data[i];
    if (!GetMonitorInfo(cur_workspace->monitor, &m_info)) {
      printf(ERROR_COULD_NOT_GET_MONITOR_INFO, active_workspace->monitor);
      continue;
    }

    int new_d_coord = abs(m_info.rcWork.left - am_info.rcWork.left);
    BOOL correct_dir = forward_search
                           ? m_info.rcWork.left >= am_info.rcWork.left
                           : m_info.rcWork.left <= am_info.rcWork.left;

    BOOL save_coords = *next_workspace != NULL
                           ? correct_dir && new_d_coord <= d_coord
                           : correct_dir;

    if (save_coords) {
      *next_workspace = wm_params->workspaces->data[i];
      d_coord = new_d_coord;
    }
  }

  return *next_workspace != NULL;
}

BOOL window_moved_to_diff_monitor(WmParams *wm_params, HWND hwnd, RECT w_rect) {
  Workspace *active_workspace = get_active_workspace(wm_params);

  MONITORINFO m_info;
  m_info.cbSize = sizeof(MONITORINFO);

  if (!GetMonitorInfo(active_workspace->monitor, &m_info)) {
    printf(ERROR_COULD_NOT_GET_MONITOR_INFO, active_workspace->monitor);
    return FALSE;
  }

  if (w_rect.left >= m_info.rcWork.left && w_rect.left <= m_info.rcWork.right) {
    return FALSE;
  }

  for (size_t i = 0; i < wm_params->workspaces->size; i++) {
    if (wm_params->workspaces->data[i] == active_workspace ||
        !wm_params->workspaces->data[i]->visible) {
      continue;
    }

    if (!GetMonitorInfo(wm_params->workspaces->data[i]->monitor, &m_info)) {
      printf(ERROR_COULD_NOT_GET_MONITOR_INFO, active_workspace->monitor);
      continue;
    }

    if (!(w_rect.left >= m_info.rcWork.left &&
          w_rect.left <= m_info.rcWork.right)) {
      continue;
    }

    Window *removed_window = NULL;
    remove_window(hwnd, wm_params->workspaces, &removed_window);
    windows_vec_add(wm_params->workspaces->data[i]->windows, removed_window);
    wm_params->active_workspace = wm_params->workspaces->data[i]->num;

    return TRUE;
  }

  return FALSE;
}

BOOL reload_wm(WmParams *wm_params) {
  printf("Reloading uwuwm...\n");

  cleanup(wm_params);

  if (!init(wm_params, TRUE)) {
    return FALSE;
  }

  calculate_and_position_visible_workspaces(wm_params);

  printf("Reload complete!\n");

  return TRUE;
}

int compare_monitors(const void *a, const void *b) {
  HMONITOR m1 = *(const HMONITOR *)a;
  HMONITOR m2 = *(const HMONITOR *)b;

  MONITORINFO m1_info, m2_info;
  m1_info.cbSize = sizeof(MONITORINFO);
  m2_info.cbSize = sizeof(MONITORINFO);

  if (!GetMonitorInfo(m1, &m1_info)) {
    printf(ERROR_COULD_NOT_GET_MONITOR_INFO, m1);
    return -1;
  }

  if (m1_info.dwFlags & MONITORINFOF_PRIMARY) {
    return -1;
  }

  if (!GetMonitorInfo(m2, &m2_info)) {
    printf(ERROR_COULD_NOT_GET_MONITOR_INFO, m2);
    return -1;
  }

  if (m2_info.dwFlags & MONITORINFOF_PRIMARY) {
    return 1;
  }

  return m1_info.rcWork.left - m2_info.rcWork.left;
}

int compare_workspaces(const void *a, const void *b) {
  const Workspace *w1 = *(const Workspace **)a;
  const Workspace *w2 = *(const Workspace **)b;

  if (w1->num > w2->num) {
    return 1;
  }

  if (w1->num < w2->num) {
    return -1;
  }

  return 0;
}

size_t get_next_min_workspace_num(WmParams *wm_params, size_t monitor_num) {
  size_t num = 1;

  while (TRUE) {
    if (wm_params->workspaces->size == 0) {
      return num;
    }

    for (size_t i = 0; i < wm_params->workspaces->size; i++) {
      int bound_monitor = NOT_FOUND;

      if (wm_params->workspaces->data[i]->num == num ||
          get_configured_monitor_by_workspace_num(wm_params->config, num,
                                                  &bound_monitor) &&
              bound_monitor != monitor_num) {
        num++;
        break;
      }

      if (i == wm_params->workspaces->size - 1) {
        return num;
      }
    }
  }
}

void set_workspace_visbility_on_monitor(WmParams *wm_params,
                                        size_t workspace_num,
                                        HMONITOR hmonitor) {
  for (size_t i = 0; i < wm_params->workspaces->size; i++) {
    if (wm_params->workspaces->data[i]->monitor != hmonitor) {
      continue;
    }

    if (wm_params->workspaces->data[i]->num == workspace_num) {
      wm_params->workspaces->data[i]->visible = TRUE;
      continue;
    }

    wm_params->workspaces->data[i]->visible = FALSE;
  }
}

HMONITOR get_monitor_by_workspace_num(WmParams *wm_params,
                                      size_t workspace_num) {
  Workspace *active_workspace = get_active_workspace(wm_params);

  int monitor_num = NOT_FOUND;

  BOOL bound_monitor_found = get_configured_monitor_by_workspace_num(
      wm_params->config, workspace_num, &monitor_num);
  return bound_monitor_found && wm_params->monitors->size > monitor_num
             ? wm_params->monitors->data[monitor_num]
             : active_workspace->monitor;
}

void activate_workspace_window(WmParams *wm_params) {
  Workspace *active_workspace = get_active_workspace(wm_params);

  if (active_workspace->windows->size == 0) {
    return;
  }

  SetForegroundWindow(active_workspace->windows->data[0]->handle);
}

void print_last_error() {
  LPVOID lpMsgBuf;
  FormatMessage(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                    FORMAT_MESSAGE_IGNORE_INSERTS,
                NULL, GetLastError(), MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                (LPTSTR)&lpMsgBuf, 0, NULL);
  wprintf(L"Last error: %hs", (LPCTSTR)lpMsgBuf);
  LocalFree(lpMsgBuf);
}