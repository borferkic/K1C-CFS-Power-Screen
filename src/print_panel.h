#ifndef __PRINT_PANEL_H__
#define __PRINT_PANEL_H__

#include "lvgl/lvgl.h"
#include "websocket_client.h"
#include "notify_consumer.h"
#include "button_container.h"
#include "file_panel.h"
#include "print_status_panel.h"
#include "tree.h"
#include "files_extra_view.h"

#include <memory>
#include <string>
#include <vector>

class PrintPanel : public NotifyConsumer {
 public:
  PrintPanel(KWebSocketClient &ws, std::mutex &lv_lock, PrintStatusPanel &ps, lv_obj_t *parent);
  ~PrintPanel();

  void consume(json &data);
  void populate_files(json &data);
  void subscribe();
  void foreground();
  void background();
  void handle_callback(lv_event_t *event);
  void handle_metadata(const std::string &path, json &data);
  void handle_print_callback(lv_event_t *event);
  void handle_btns(lv_event_t *event);
  
  static void _handle_callback(lv_event_t *event) {
    PrintPanel *panel = (PrintPanel*)event->user_data;
    panel->handle_callback(event);
  };

  static void _handle_print_callback(lv_event_t *event) {
    PrintPanel *panel = (PrintPanel*)event->user_data;
    panel->handle_print_callback(event);
  };

  static void _handle_btns(lv_event_t *event) {
    PrintPanel *panel = (PrintPanel*)event->user_data;
    panel->handle_btns(event);
  };

  static void _handle_file_card(lv_event_t *event) {
    PrintPanel *panel = (PrintPanel*)event->user_data;
    panel->handle_file_card(event);
  };
  // Opens the start dialog of a file. `ask` adds a confirmation on the printers that have no start dialog.
  void begin_print_flow(const std::string &path, bool ask = false);

 private:
  struct FileCard {
    lv_obj_t *card;
    lv_obj_t *thumbnail;
    std::string path;
    Tree *node;
    bool directory;
    std::string thumbnail_source;
    lv_obj_t *subtitle = NULL;
    lv_obj_t *check = NULL;  // selection box, only visible in select mode
  };

  void show_dir(Tree *dir, uint32_t sort_type);
  // Local / USB switch: the USB drive is exposed to Moonraker through a "USB" link inside the gcodes folder.
  void sync_usb_link();
  void set_storage(bool usb);
  void update_storage_buttons();
  // Local / USB / Timelapse / History: 0..3. Timelapse and History replace the file list with FilesExtraView.
  void show_extra(FilesExtraView::Mode mode);
  void show_file_widgets(bool visible);
  void update_sort_buttons();
  void show_file_detail(Tree *f);
  void set_detail_visible(bool visible);  // the file and its buttons, or a hint when there is no file
  void refresh_print_button();            // green when a print can start
  void handle_file_card(lv_event_t *event);
  void request_file_metadata(Tree *file);
  void update_file_card(const std::string &path, json &metadata);
  void select_file_card(FileCard &card);
  void show_delete_confirmation();
  void hide_delete_confirmation();

  // Select mode: mark several files and delete them in one go.
  void set_select_mode(bool on);
  void toggle_selected(FileCard &card);
  void refresh_select_ui();
  void show_batch_delete_confirmation();
  void delete_next_in_batch(size_t index);

  // Start print: asks for the bed mesh mode and the adaptive purge line (PS_ switches of the Power Script) before sending
  // the print. Printers without those pins start the print straight away.
  struct StartDialog;
  void show_start_dialog(const std::string &path, bool has_mesh, int mesh_mode, bool has_purge, bool purge_on);
  void start_print_now(const std::string &path, const std::string &prepare_script);
  static void _start_dialog_event(lv_event_t *event);
  
  KWebSocketClient &ws;
  lv_obj_t *files_cont;

  // prompt
  lv_obj_t *prompt_cont;
  lv_obj_t *msgbox;
  lv_obj_t *job_btn;
  lv_obj_t *cancel_btn;
  lv_obj_t *queue_btn;

  lv_obj_t *left_cont;
  lv_obj_t *storage_row = NULL;
  lv_obj_t *local_btn = NULL;
  lv_obj_t *usb_btn = NULL;
  lv_obj_t *timelapse_btn = NULL;
  lv_obj_t *history_btn = NULL;
  int view_mode = 0;
  std::unique_ptr<FilesExtraView> extra_view;
  bool usb_view = false;
  bool usb_missing = false;
  lv_obj_t *file_table_btns;
  lv_obj_t *refresh_btn;
  lv_obj_t *modified_sort_btn;
  lv_obj_t *az_sort_btn;
  lv_obj_t *count_label = NULL;
  lv_obj_t *delete_btn = NULL;
  lv_obj_t *action_row = NULL;
  lv_obj_t *detail_hint = NULL;
  bool print_blocked = false;
  bool sort_modified = true;
  
  lv_obj_t *file_grid;
  lv_obj_t *file_view;
  ButtonContainer print_btn;
  lv_obj_t *delete_confirm_cont;
  lv_obj_t *delete_confirm_box;
  lv_obj_t *delete_confirm_label;
  lv_obj_t *delete_accept_btn;
  lv_obj_t *delete_cancel_btn;
  Tree root;
  Tree *cur_dir;
  Tree *cur_file;
  Tree *delete_target;
  FilePanel file_panel;
  PrintStatusPanel &print_status;
  uint32_t sorted_by;
  std::vector<FileCard> file_cards;

  bool select_mode = false;
  std::vector<std::string> selected;      // full paths of the marked files
  std::vector<std::string> delete_batch;  // paths being deleted after the confirmation
  lv_obj_t *select_btn = NULL;
  lv_obj_t *select_bar = NULL;
  lv_obj_t *select_info = NULL;
  lv_obj_t *select_delete_btn = NULL;
  lv_obj_t *select_cancel_btn = NULL;
  lv_obj_t *delete_title = NULL;

};

#endif // __PRINT_PANEL_H__
