#include "common.h"
#include "eventloop.h"

void main(void) {
  WmParams wm_params = {0};

  if (!init(&wm_params, FALSE)) {
    printf("Initialization failed! Exiting...\n");
    cleanup(&wm_params);

    return;
  }

  calculate_windows_init(&wm_params);
  position_workspaces_windows(&wm_params, 0);

  start_event_loop(&wm_params);

  restore_windows(&wm_params);
  cleanup(&wm_params);

  CoUninitialize();
}